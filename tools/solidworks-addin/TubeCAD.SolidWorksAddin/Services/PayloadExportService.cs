using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using SolidWorks.Interop.sldworks;
using SolidWorks.Interop.swconst;
using TubeCAD.SolidWorksAddin.Models;

namespace TubeCAD.SolidWorksAddin.Services
{
    public class PayloadExportService
    {
        private const int EdgeSampleCount = 12;
        private const int OdEdgeSampleCount = 24;
        private const double OdRadiusToleranceMeters = 0.0015;
        private readonly SldWorks _solidWorksApp;
        private readonly StringBuilder _centerlineWarnings = new StringBuilder();
        private readonly StringBuilder _autoDetectFeatureScan = new StringBuilder();
        private readonly List<Point3Meters> _centerlineAxisSamples = new List<Point3Meters>();
        private int _autoDetectVisitedFeatures;
        private int _autoDetectCandidateFeatures;
        private int _autoDetectExportedFeatures;
        private int _autoDetectSkippedFeatures;
        private int _lastCenterlineSegmentCount;

        public PayloadExportService(SldWorks solidWorksApp)
        {
            _solidWorksApp = solidWorksApp;
        }

        public PayloadExportResult ExportActivePart(string outputFolder)
        {
            var result = new PayloadExportResult { OutputFolder = outputFolder ?? "" };

            try
            {
                if (_solidWorksApp == null)
                {
                    result.ErrorMessage = "SolidWorks application object is not available.";
                    return result;
                }

                if (string.IsNullOrWhiteSpace(result.OutputFolder))
                {
                    result.ErrorMessage = "Output folder is required.";
                    return result;
                }

                var model = _solidWorksApp.ActiveDoc as ModelDoc2;
                if (model == null)
                {
                    result.ErrorMessage = "Open a SolidWorks part before running TubeCAD export.";
                    return result;
                }

                if (model.GetType() != (int)swDocumentTypes_e.swDocPART)
                {
                    result.ErrorMessage = "TubeCAD payload export supports active Part documents only.";
                    return result;
                }

                Directory.CreateDirectory(result.OutputFolder);
                result.StepPath = Path.Combine(result.OutputFolder, "tube_trimmed.step");
                result.MetadataPath = Path.Combine(result.OutputFolder, "tube_metadata.json");

                int errors = 0;
                int warnings = 0;
                bool saved = model.Extension.SaveAs(
                    result.StepPath,
                    (int)swSaveAsVersion_e.swSaveAsCurrentVersion,
                    (int)swSaveAsOptions_e.swSaveAsOptions_Silent,
                    null,
                    ref errors,
                    ref warnings);

                if (!saved)
                {
                    result.ErrorMessage = $"Failed to export STEP. SolidWorks error code: {errors}.";
                    if (warnings != 0)
                    {
                        result.Warnings.Add($"SolidWorks STEP export warning code: {warnings}.");
                    }
                    return result;
                }

                WriteMetadata(model, result.MetadataPath);
                result.CenterlineSegmentCount = _lastCenterlineSegmentCount;
                result.NotchCount = _autoDetectExportedFeatures;
                result.Success = true;
                return result;
            }
            catch (Exception ex)
            {
                result.ErrorMessage = "TubeCAD payload export stopped: " + ex.GetType().Name + ": " + ex.Message;
                TryWritePayloadExportError(result.OutputFolder, ex);
                return result;
            }
        }

        private void ResetDiagnostics()
        {
            _autoDetectVisitedFeatures = 0;
            _autoDetectCandidateFeatures = 0;
            _autoDetectExportedFeatures = 0;
            _autoDetectSkippedFeatures = 0;
            _lastCenterlineSegmentCount = 0;
            _centerlineWarnings.Clear();
            _autoDetectFeatureScan.Clear();
            _centerlineAxisSamples.Clear();
        }

        private void WriteMetadata(ModelDoc2 model, string metadataPath)
        {
            ResetDiagnostics();
            string od = ReadNumericCustomPropertyJson(model, "OuterDiameterMm");
            string wt = ReadNumericCustomPropertyJson(model, "WallThicknessMm");
            double outerDiameterMm = ReadNumericCustomPropertyMm(model, "OuterDiameterMm");
            double outerRadiusMeters = outerDiameterMm * 0.0005;

            var json = new StringBuilder();
            json.AppendLine("{");
            json.AppendLine("  \"schemaVersion\": 1,");
            json.AppendLine($"  \"source\": {{\"system\": \"SolidWorks\", \"version\": \"2025\", \"documentPath\": \"{JsonEscape(model.GetPathName())}\", \"bodyName\": \"ActivePart\"}},");
            json.AppendLine("  \"units\": \"mm\",");
            json.AppendLine("  \"stepFile\": \"tube_trimmed.step\",");
            json.AppendLine($"  \"tube\": {{\"id\": 1, \"name\": \"{JsonEscape(model.GetTitle())}\", \"outerDiameterMm\": {od}, \"wallThicknessMm\": {wt}}},");
            json.AppendLine("  \"centerline\": [");
            json.Append(ReadTubeCenterlineJson(model));
            json.AppendLine("  ],");
            json.AppendLine($"  \"centerlineDiagnostics\": {CenterlineDiagnosticsJson()},");
            json.AppendLine("  \"notches\": [");
            json.Append(ReadTubeNotchesJson(model, outerRadiusMeters));
            json.AppendLine("  ],");
            json.AppendLine($"  \"autoDetectDiagnostics\": {AutoDetectDiagnosticsJson()},");
            json.AppendLine("  \"autoDetectFeatureScan\": [");
            json.Append(_autoDetectFeatureScan);
            if (_autoDetectFeatureScan.Length > 0)
            {
                json.AppendLine();
            }
            json.AppendLine("  ]");
            json.AppendLine("}");
            File.WriteAllText(metadataPath, json.ToString(), Encoding.UTF8);
        }

        private string ReadCustomProperty(ModelDoc2 model, string name)
        {
            ICustomPropertyManager mgr = model.Extension.CustomPropertyManager[""];
            string valueOut = "";
            string resolvedValue = "";
            bool wasResolved = false;
            bool linkedToProperty = false;
            mgr.Get6(name, false, out valueOut, out resolvedValue, out wasResolved, out linkedToProperty);
            return string.IsNullOrEmpty(resolvedValue) ? valueOut : resolvedValue;
        }

        private string ReadNumericCustomPropertyJson(ModelDoc2 model, string name)
        {
            string raw = ReplaceOrdinalIgnoreCase((ReadCustomProperty(model, name) ?? "").Trim(), "mm", "")
                .Replace(" ", "")
                .Replace(",", ".");
            if (!IsJsonNumberLiteral(raw))
            {
                throw new InvalidOperationException($"Custom property {name} must be a numeric millimeter value.");
            }
            return raw;
        }

        private double ReadNumericCustomPropertyMm(ModelDoc2 model, string name)
        {
            string raw = ReplaceOrdinalIgnoreCase((ReadCustomProperty(model, name) ?? "").Trim(), "mm", "")
                .Replace(" ", "")
                .Replace(",", ".");
            if (!double.TryParse(raw, NumberStyles.Float, CultureInfo.InvariantCulture, out double value) ||
                double.IsNaN(value) ||
                double.IsInfinity(value))
            {
                throw new InvalidOperationException($"Custom property {name} must be a numeric millimeter value.");
            }
            return value;
        }

        private string ReadTubeCenterlineJson(ModelDoc2 model)
        {
            dynamic feat = model.FirstFeature();
            while (feat != null)
            {
                if (StringEquals((string)feat.Name, "TubeCenterline"))
                {
                    return ReadSketchSegmentsJson(feat);
                }
                feat = feat.GetNextFeature();
            }
            throw new InvalidOperationException("Required 3D sketch named TubeCenterline was not found.");
        }

        private string ReadTubeNotchesJson(ModelDoc2 model, double outerRadiusMeters)
        {
            var json = new StringBuilder();
            dynamic feat = model.FirstFeature();
            int autoIndex = 0;

            while (feat != null)
            {
                _autoDetectVisitedFeatures++;
                AppendAutoDetectFeatureScan(feat, _autoDetectVisitedFeatures);

                if (IsAutoNotchCandidate(feat))
                {
                    _autoDetectCandidateFeatures++;
                    string notchId = ExportNotchId(feat, autoIndex + 1);
                    string featureJson = NotchFeatureJson(model, feat, notchId, !IsTubeNotchFeature(feat), outerRadiusMeters);
                    if (!string.IsNullOrEmpty(featureJson))
                    {
                        if (json.Length > 0)
                        {
                            json.AppendLine(",");
                        }
                        json.Append(featureJson);
                        _autoDetectExportedFeatures++;
                        if (!IsTubeNotchFeature(feat))
                        {
                            autoIndex++;
                        }
                    }
                    else
                    {
                        _autoDetectSkippedFeatures++;
                    }
                }

                feat = feat.GetNextFeature();
            }

            if (json.Length > 0)
            {
                json.AppendLine();
            }
            return json.ToString();
        }

        private void AppendAutoDetectFeatureScan(dynamic feat, int featureIndex)
        {
            try
            {
                string typeName = SafeFeatureTypeName(feat);
                bool excluded = IsExcludedFeatureType(typeName);
                bool cutLike = IsCutLikeFeature(feat, typeName);
                int loopCount = CountValidBoundaryLoops(feat);
                bool candidate = !excluded && cutLike && loopCount > 0 && (IsTubeNotchFeature(feat) || loopCount <= 12);
                AppendScanItem(featureIndex, (string)feat.Name, typeName, excluded, cutLike, loopCount, candidate);
            }
            catch
            {
                AppendScanItem(featureIndex, "<scan-error>", "", false, false, 0, false);
            }
        }

        private void AppendScanItem(int index, string name, string typeName, bool excluded, bool cutLike, int loopCount, bool candidate)
        {
            if (_autoDetectFeatureScan.Length > 0)
            {
                _autoDetectFeatureScan.AppendLine(",");
            }
            _autoDetectFeatureScan.Append("    {");
            _autoDetectFeatureScan.Append($"\"index\":{index}");
            _autoDetectFeatureScan.Append($",\"name\":\"{JsonEscape(name)}\"");
            _autoDetectFeatureScan.Append($",\"typeName\":\"{JsonEscape(typeName)}\"");
            _autoDetectFeatureScan.Append($",\"excluded\":{JsonBool(excluded)}");
            _autoDetectFeatureScan.Append($",\"cutLike\":{JsonBool(cutLike)}");
            _autoDetectFeatureScan.Append($",\"loopCount\":{loopCount}");
            _autoDetectFeatureScan.Append($",\"candidate\":{JsonBool(candidate)}");
            _autoDetectFeatureScan.Append("}");
        }

        private bool IsAutoNotchCandidate(dynamic feat)
        {
            string typeName = SafeFeatureTypeName(feat);
            if (IsExcludedFeatureType(typeName) || !IsCutLikeFeature(feat, typeName))
            {
                return false;
            }
            int loopCount = CountValidBoundaryLoops(feat);
            return loopCount > 0 && (IsTubeNotchFeature(feat) || loopCount <= 12);
        }

        private string NotchFeatureJson(ModelDoc2 model, dynamic notchFeature, string notchId, bool autoDetected, double outerRadiusMeters)
        {
            dynamic sketchFeature = FindFirstSketchSubFeature(notchFeature);
            string typeName = SafeFeatureTypeName(notchFeature);
            string affectedOdLoopJson = ReadAffectedOdBoundaryLoopsJson(notchFeature, notchId, outerRadiusMeters, "        ");
            string featureOdLoopJson = string.IsNullOrWhiteSpace(affectedOdLoopJson)
                ? ReadFeatureOdBoundaryLoopsJson(notchFeature, notchId, outerRadiusMeters, "        ")
                : affectedOdLoopJson;
            BodyOdLoopScanResult bodyOdScan = null;
            string odLoopJson = featureOdLoopJson;
            bool usedBodyOdFallback = false;
            if (string.IsNullOrWhiteSpace(odLoopJson))
            {
                bodyOdScan = ScanBodyOdBoundaryLoops(model, notchFeature, outerRadiusMeters);
                odLoopJson = BodyOdBoundaryLoopsJson(bodyOdScan, notchId, "        ");
                usedBodyOdFallback = !string.IsNullOrWhiteSpace(odLoopJson);
            }

            var json = new StringBuilder();
            json.AppendLine("    {");
            json.AppendLine($"      \"id\": \"{JsonEscape(notchId)}\",");
            json.AppendLine($"      \"sourceFeature\": \"{JsonEscape(notchId)}\",");
            json.AppendLine($"      \"sourceSolidWorksFeature\": \"{JsonEscape((string)notchFeature.Name)}\",");
            json.AppendLine($"      \"sourceFeatureType\": \"{JsonEscape(typeName)}\",");
            json.AppendLine($"      \"autoDetected\": {JsonBool(autoDetected)},");
            json.AppendLine(sketchFeature == null
                ? "      \"sourceSketch\": null,"
                : $"      \"sourceSketch\": \"{JsonEscape((string)sketchFeature.Name)}\",");
            json.AppendLine("      \"extraction\": \"autoFeatureCutBoundary\",");
            json.AppendLine("      \"boundaryLoops\": [");
            json.Append(ReadNotchBoundaryLoopsJson(notchFeature, notchId, "        "));
            json.AppendLine("      ],");
            json.AppendLine("      \"odBoundaryLoops\": [");
            json.Append(odLoopJson);
            json.AppendLine("      ],");
            json.AppendLine($"      \"odExtractionDiagnostics\": {OdExtractionDiagnosticsJson(notchFeature, outerRadiusMeters, bodyOdScan, usedBodyOdFallback)},");
            json.AppendLine("      \"cutExtrude\": {");
            json.Append(ReadCutExtrudeJson(notchFeature, sketchFeature, notchId, "        "));
            json.AppendLine("      },");
            string profileWarning = "";
            string profileJson = "";
            if (sketchFeature == null)
            {
                profileWarning = "No sketch subfeature found for this cut feature.";
            }
            else
            {
                profileJson = TryReadSketchSegmentsJsonWithIndent(
                    sketchFeature,
                    "        ",
                    "notch profile sketch",
                    false,
                    out profileWarning);
            }
            json.AppendLine($"      \"profileDiagnostics\": {{\"warning\": \"{JsonEscape(profileWarning)}\"}},");
            json.AppendLine("      \"profileSegments\": [");
            if (!string.IsNullOrEmpty(profileJson))
            {
                json.Append(profileJson);
            }
            json.AppendLine("      ]");
            json.Append("    }");
            return json.ToString();
        }

        private string ReadNotchBoundaryLoopsJson(dynamic notchFeature, string exportFeatureName, string indent)
        {
            try
            {
                object[] faces = ToObjectArray(notchFeature.GetFaces());
                if (faces.Length == 0)
                {
                    return "";
                }

                var json = new StringBuilder();
                int loopId = 1;
                foreach (dynamic face in faces)
                {
                    object[] loops = ToObjectArray(face.GetLoops());
                    if (loops.Length > 0)
                    {
                        foreach (dynamic loopObj in loops)
                        {
                            object[] loopEdges = ToObjectArray(loopObj.GetEdges());
                            if (loopEdges.Length > 0)
                            {
                                AppendBoundaryLoopJson(json, exportFeatureName, loopId++, loopEdges, indent);
                            }
                        }
                    }
                    else
                    {
                        object[] faceEdges = ToObjectArray(face.GetEdges());
                        if (faceEdges.Length > 0)
                        {
                            AppendBoundaryLoopJson(json, exportFeatureName, loopId++, faceEdges, indent);
                        }
                    }
                }

                if (json.Length > 0)
                {
                    json.AppendLine();
                }
                return json.ToString();
            }
            catch
            {
                return "";
            }
        }

        private string ReadFeatureOdBoundaryLoopsJson(dynamic notchFeature, string exportFeatureName, double outerRadiusMeters, string indent)
        {
            try
            {
                object[] faces = ToObjectArray(notchFeature.GetFaces());
                var json = new StringBuilder();
                int loopId = 1;
                foreach (dynamic face in faces)
                {
                    bool faceIsOuterCylinder = FaceIsOuterCylinder(face, outerRadiusMeters);
                    foreach (dynamic loopObj in ToObjectArray(face.GetLoops()))
                    {
                        object[] loopEdges = ToObjectArray(loopObj.GetEdges());
                        // Some SolidWorks cut features expose the modified OD face directly.
                        // Others expose only generated cut faces, where the OD edge is found by adjacency.
                        object[] odEdges = faceIsOuterCylinder
                            ? loopEdges
                            : FilterOdAdjacentEdges(loopEdges, outerRadiusMeters);
                        if (odEdges.Length >= 2)
                        {
                            AppendOdBoundaryLoopJson(json, exportFeatureName, loopId++, odEdges, indent);
                        }
                    }
                }

                if (json.Length > 0)
                {
                    json.AppendLine();
                }
                return json.ToString();
            }
            catch
            {
                return "";
            }
        }

        private string ReadAffectedOdBoundaryLoopsJson(dynamic notchFeature, string exportFeatureName, double outerRadiusMeters, string indent)
        {
            try
            {
                object[] affectedFaces = ToObjectArray(notchFeature.GetAffectedFaces());
                if (affectedFaces.Length == 0)
                {
                    return "";
                }

                var json = new StringBuilder();
                int loopId = 1;
                foreach (dynamic face in affectedFaces)
                {
                    if (!FaceIsOuterCylinder(face, outerRadiusMeters))
                    {
                        continue;
                    }

                    foreach (dynamic loopObj in ToObjectArray(face.GetLoops()))
                    {
                        object[] loopEdges = ToObjectArray(loopObj.GetEdges());
                        if (loopEdges.Length >= 2 && !IsOuterLoop(loopObj))
                        {
                            AppendAffectedOdBoundaryLoopJson(json, exportFeatureName, loopId++, loopEdges, indent);
                        }
                    }
                }

                if (json.Length > 0)
                {
                    json.AppendLine();
                }
                return json.ToString();
            }
            catch
            {
                return "";
            }
        }

        private string ReadCutExtrudeJson(dynamic notchFeature, dynamic sketchFeature, string notchId, string indent)
        {
            bool accessGranted = false;
            IExtrudeFeatureData2 definition = null;
            try
            {
                object rawDefinition = notchFeature.GetDefinition();
                definition = rawDefinition as IExtrudeFeatureData2;
                if (rawDefinition == null)
                {
                    return UnavailableCutExtrudeJson(indent, "Feature definition is not available.");
                }
                if (definition == null)
                {
                    return UnavailableCutExtrudeJson(indent, "Feature definition is not IExtrudeFeatureData2: " + rawDefinition.GetType().FullName);
                }

                var model = _solidWorksApp.ActiveDoc as ModelDoc2;
                if (model == null)
                {
                    return UnavailableCutExtrudeJson(indent, "Active SolidWorks document is not available for AccessSelections.");
                }

                try
                {
                    accessGranted = definition.IAccessSelections(model, null);
                }
                catch (Exception ex)
                {
                    return UnavailableCutExtrudeJson(indent, "AccessSelections failed: " + ex.GetType().Name + ": " + ex.Message);
                }

                var contourJson = new StringBuilder();
                int exportedContourCount = 0;
                object[] contours = ReadExtrudeContours(definition);
                for (int i = 0; i < contours.Length; i++)
                {
                    string oneContour = CutExtrudeContourJson(contours[i], notchId, i + 1, indent + "    ");
                    if (string.IsNullOrWhiteSpace(oneContour))
                    {
                        continue;
                    }
                    if (contourJson.Length > 0)
                    {
                        contourJson.AppendLine(",");
                    }
                    contourJson.Append(oneContour);
                    exportedContourCount++;
                }

                string contourWarning = "";
                if (exportedContourCount == 0)
                {
                    string fallbackContour = SketchFallbackCutExtrudeContourJson(sketchFeature, notchId, indent + "    ", out contourWarning);
                    if (!string.IsNullOrWhiteSpace(fallbackContour))
                    {
                        contourJson.Append(fallbackContour);
                        exportedContourCount = 1;
                    }
                }

                if (exportedContourCount == 0)
                {
                    string warning = string.IsNullOrWhiteSpace(contourWarning)
                        ? "ExtrudeFeatureData2 contours unavailable and sketch fallback had no exportable non-construction segments."
                        : contourWarning;
                    return UnavailableCutExtrudeJson(indent, warning);
                }

                var json = new StringBuilder();
                json.AppendLine($"{indent}\"available\": true,");
                json.AppendLine($"{indent}\"sourceFeatureType\": \"{JsonEscape(SafeFeatureTypeName(notchFeature))}\",");
                json.AppendLine($"{indent}\"sourceSolidWorksFeature\": \"{JsonEscape((string)notchFeature.Name)}\",");
                json.AppendLine($"{indent}\"depthMm\": {Fmt(Mm(ReadExtrudeDepthMeters(definition)))},");
                json.AppendLine($"{indent}\"direction\": {ReadExtrudeDirectionJson(definition)},");
                json.AppendLine($"{indent}\"endCondition\": \"{JsonEscape(ReadExtrudeEndCondition(definition))}\",");
                json.AppendLine($"{indent}\"contours\": [");
                json.Append(contourJson);
                json.AppendLine();
                json.AppendLine($"{indent}],");
                json.Append($"{indent}\"diagnostics\": {{\"accessSelectionsOk\": {JsonBool(accessGranted)}, \"contourCount\": {contours.Length}, \"exportedContourCount\": {exportedContourCount}, \"warning\": \"{JsonEscape(contourWarning)}\"}}");
                return json.ToString();
            }
            catch (Exception ex)
            {
                return UnavailableCutExtrudeJson(indent, ex.GetType().Name + ": " + ex.Message);
            }
            finally
            {
                if (accessGranted && definition != null)
                {
                    try
                    {
                        definition.ReleaseSelectionAccess();
                    }
                    catch
                    {
                    }
                }
            }
        }

        private string UnavailableCutExtrudeJson(string indent, string warning)
        {
            return $"{indent}\"available\": false,\n" +
                   $"{indent}\"contours\": [],\n" +
                   $"{indent}\"diagnostics\": {{\"accessSelectionsOk\": false, \"contourCount\": 0, \"exportedContourCount\": 0, \"warning\": \"{JsonEscape(warning)}\"}}\n";
        }

        private object[] ReadExtrudeContours(dynamic definition)
        {
            try
            {
                object[] contours = ToObjectArray(definition.Contours);
                if (contours.Length > 0)
                {
                    return contours;
                }
            }
            catch
            {
            }

            try
            {
                int count = Convert.ToInt32(definition.GetContoursCount(), CultureInfo.InvariantCulture);
                if (count <= 0)
                {
                    return Array.Empty<object>();
                }
                return ToObjectArray(definition.IGetContours(count));
            }
            catch
            {
                return Array.Empty<object>();
            }
        }

        private double ReadExtrudeDepthMeters(dynamic definition)
        {
            try
            {
                return Convert.ToDouble(definition.GetDepth(true), CultureInfo.InvariantCulture);
            }
            catch
            {
            }
            try
            {
                return Convert.ToDouble(definition.Depth, CultureInfo.InvariantCulture);
            }
            catch
            {
                return 0.0;
            }
        }

        private string ReadExtrudeDirectionJson(dynamic definition)
        {
            try
            {
                if (Convert.ToBoolean(definition.ReverseDirection, CultureInfo.InvariantCulture))
                {
                    return "[0,0,-1]";
                }
            }
            catch
            {
            }
            return "[0,0,1]";
        }

        private string ReadExtrudeEndCondition(dynamic definition)
        {
            try
            {
                return Convert.ToString(definition.GetEndCondition(true), CultureInfo.InvariantCulture);
            }
            catch
            {
                return "";
            }
        }

        private string CutExtrudeContourJson(dynamic contour, string notchId, int contourIndex, string indent)
        {
            object[] segments = ReadContourSketchSegments(contour);
            if (segments.Length == 0)
            {
                return "";
            }

            var segmentJson = new StringBuilder();
            for (int i = 0; i < segments.Length; i++)
            {
                    string oneSegment = SketchSegmentJsonList(segments[i], notchId + "_contour", i, indent + "    ", "cut-extrude contour", null);
                if (string.IsNullOrWhiteSpace(oneSegment))
                {
                    continue;
                }
                if (segmentJson.Length > 0)
                {
                    segmentJson.AppendLine(",");
                }
                segmentJson.Append(oneSegment.TrimEnd());
            }

            if (segmentJson.Length == 0)
            {
                return "";
            }

            var json = new StringBuilder();
            json.AppendLine($"{indent}{{");
            json.AppendLine($"{indent}  \"id\": \"{JsonEscape(notchId + "_contour_" + contourIndex)}\",");
            json.AppendLine($"{indent}  \"closed\": true,");
            json.AppendLine($"{indent}  \"sourceSketch\": \"\",");
            json.AppendLine($"{indent}  \"segments\": [");
            json.Append(segmentJson);
            json.AppendLine();
            json.AppendLine($"{indent}  ]");
            json.Append($"{indent}}}");
            return json.ToString();
        }

        private string SketchFallbackCutExtrudeContourJson(dynamic sketchFeature, string notchId, string indent, out string warning)
        {
            warning = "";
            if (sketchFeature == null)
            {
                warning = "ExtrudeFeatureData2 contours unavailable and no sketch subfeature was found.";
                return "";
            }

            try
            {
                dynamic sketch = sketchFeature.GetSpecificFeature2();
                if (sketch == null)
                {
                    warning = "ExtrudeFeatureData2 contours unavailable and sketch subfeature has no Sketch object.";
                    return "";
                }

                object[] segments = ToObjectArray(sketch.GetSketchSegments());
                if (segments.Length == 0)
                {
                    warning = "ExtrudeFeatureData2 contours unavailable and source sketch has no segments.";
                    return "";
                }

                var segmentJson = new StringBuilder();
                int exported = 0;
                int skippedConstruction = 0;
                // SolidWorks sketch segment points are already in model coordinates for the
                // cut-feature sketches tested here. Applying ModelToSketchTransform inverse
                // rotates some contours into sketch-local planes and poisons worker routing.
                MathTransform sketchToModel = null;
                for (int i = 0; i < segments.Length; i++)
                {
                    if (IsConstructionSketchSegment(segments[i]))
                    {
                        skippedConstruction++;
                        continue;
                    }

                    string oneSegment = SketchSegmentJsonList(segments[i], (string)sketchFeature.Name, i, indent + "    ", "cut-extrude sketch fallback", sketchToModel);
                    if (string.IsNullOrWhiteSpace(oneSegment))
                    {
                        continue;
                    }
                    if (segmentJson.Length > 0)
                    {
                        segmentJson.AppendLine(",");
                    }
                    segmentJson.Append(oneSegment.TrimEnd());
                    exported += CountJsonObjects(oneSegment);
                }

                if (segmentJson.Length == 0)
                {
                    warning = "ExtrudeFeatureData2 contours unavailable and source sketch had no exportable non-construction segments.";
                    return "";
                }

                warning = "ExtrudeFeatureData2 contours unavailable; used source sketch fallback with " +
                          exported.ToString(CultureInfo.InvariantCulture) +
                          " exported segments and " +
                          skippedConstruction.ToString(CultureInfo.InvariantCulture) +
                          " skipped construction segments; sketchToModelTransform=" +
                          "notApplied_pointsAlreadyModelSpace.";

                var json = new StringBuilder();
                json.AppendLine($"{indent}{{");
                json.AppendLine($"{indent}  \"id\": \"{JsonEscape(notchId + "_sketch_fallback_contour_1")}\",");
                json.AppendLine($"{indent}  \"closed\": true,");
                json.AppendLine($"{indent}  \"sourceSketch\": \"{JsonEscape((string)sketchFeature.Name)}\",");
                json.AppendLine($"{indent}  \"segments\": [");
                json.Append(segmentJson);
                json.AppendLine();
                json.AppendLine($"{indent}  ]");
                json.Append($"{indent}}}");
                return json.ToString();
            }
            catch (Exception ex)
            {
                warning = "ExtrudeFeatureData2 contours unavailable and sketch fallback failed: " + ex.GetType().Name + ": " + ex.Message;
                return "";
            }
        }

        private static bool IsConstructionSketchSegment(object segment)
        {
            try
            {
                dynamic s = segment;
                return Convert.ToBoolean(s.ConstructionGeometry, CultureInfo.InvariantCulture);
            }
            catch
            {
                return false;
            }
        }

        private object[] ReadContourSketchSegments(dynamic contour)
        {
            try
            {
                object[] segments = ToObjectArray(contour.GetSketchSegments());
                if (segments.Length > 0)
                {
                    return segments;
                }
            }
            catch
            {
            }

            try
            {
                int count = Convert.ToInt32(contour.GetSketchSegmentsCount(), CultureInfo.InvariantCulture);
                if (count <= 0)
                {
                    return Array.Empty<object>();
                }
                return ToObjectArray(contour.IGetSketchSegments(count));
            }
            catch
            {
                return Array.Empty<object>();
            }
        }

        private string OdExtractionDiagnosticsJson(
            dynamic notchFeature,
            double outerRadiusMeters,
            BodyOdLoopScanResult bodyOdScan,
            bool usedBodyOdFallback)
        {
            try
            {
                object[] faces = ToObjectArray(notchFeature.GetFaces());
                int faceCount = 0;
                int loopCount = 0;
                int edgeCount = 0;
                int directOdFaceCount = 0;
                int adjacentOdEdgeCount = 0;
                int cylinderFaceCount = 0;
                int affectedFaceCount = 0;
                int affectedOdFaceCount = 0;
                int affectedOdInnerLoopCount = 0;
                var radii = new System.Collections.Generic.List<double>();

                foreach (dynamic face in faces)
                {
                    faceCount++;
                    double radius = 0.0;
                    if (TryGetCylinderRadius(face, out radius))
                    {
                        cylinderFaceCount++;
                        radii.Add(radius);
                        if (Math.Abs(radius - outerRadiusMeters) <= OdRadiusToleranceMeters)
                        {
                            directOdFaceCount++;
                        }
                    }

                    foreach (dynamic loopObj in ToObjectArray(face.GetLoops()))
                    {
                        loopCount++;
                        foreach (dynamic edge in ToObjectArray(loopObj.GetEdges()))
                        {
                            edgeCount++;
                            if (EdgeTouchesOuterCylinder(edge, outerRadiusMeters))
                            {
                                adjacentOdEdgeCount++;
                            }
                        }
                    }
                }

                foreach (dynamic face in ToObjectArray(notchFeature.GetAffectedFaces()))
                {
                    affectedFaceCount++;
                    if (!FaceIsOuterCylinder(face, outerRadiusMeters))
                    {
                        continue;
                    }
                    affectedOdFaceCount++;
                    foreach (dynamic loopObj in ToObjectArray(face.GetLoops()))
                    {
                        if (!IsOuterLoop(loopObj) && ToObjectArray(loopObj.GetEdges()).Length >= 2)
                        {
                            affectedOdInnerLoopCount++;
                        }
                    }
                }

                return "{"
                    + "\"faceCount\":" + faceCount
                    + ",\"loopCount\":" + loopCount
                    + ",\"edgeCount\":" + edgeCount
                    + ",\"cylinderFaceCount\":" + cylinderFaceCount
                    + ",\"directOdFaceCount\":" + directOdFaceCount
                    + ",\"adjacentOdEdgeCount\":" + adjacentOdEdgeCount
                    + ",\"affectedFaceCount\":" + affectedFaceCount
                    + ",\"affectedOdFaceCount\":" + affectedOdFaceCount
                    + ",\"affectedOdInnerLoopCount\":" + affectedOdInnerLoopCount
                    + ",\"targetOuterRadiusMeters\":" + Fmt(outerRadiusMeters)
                    + ",\"cylinderRadiiMeters\":[" + JoinDoubles(radii) + "]"
                    + ",\"usedBodyOdFallback\":" + JsonBool(usedBodyOdFallback)
                    + ",\"bodyScan\":" + BodyOdScanDiagnosticsJson(bodyOdScan)
                    + "}";
            }
            catch (Exception ex)
            {
                return "{\"error\":\"" + JsonEscape(ex.GetType().Name + ": " + ex.Message) + "\"}";
            }
        }

        private sealed class Point3Meters
        {
            public double X;
            public double Y;
            public double Z;
        }

        private sealed class EdgeTraversal
        {
            public object Edge;
            public bool Reversed;
        }

        private sealed class Bounds3Meters
        {
            public double MinX = double.PositiveInfinity;
            public double MinY = double.PositiveInfinity;
            public double MinZ = double.PositiveInfinity;
            public double MaxX = double.NegativeInfinity;
            public double MaxY = double.NegativeInfinity;
            public double MaxZ = double.NegativeInfinity;

            public bool IsValid
            {
                get { return MinX <= MaxX && MinY <= MaxY && MinZ <= MaxZ; }
            }

            public double Diagonal
            {
                get
                {
                    if (!IsValid)
                    {
                        return 0.0;
                    }
                    double dx = MaxX - MinX;
                    double dy = MaxY - MinY;
                    double dz = MaxZ - MinZ;
                    return Math.Sqrt(dx * dx + dy * dy + dz * dz);
                }
            }

            public Point3Meters Center
            {
                get
                {
                    return new Point3Meters
                    {
                        X = (MinX + MaxX) * 0.5,
                        Y = (MinY + MaxY) * 0.5,
                        Z = (MinZ + MaxZ) * 0.5
                    };
                }
            }

            public void Include(Point3Meters point)
            {
                if (point == null)
                {
                    return;
                }
                MinX = Math.Min(MinX, point.X);
                MinY = Math.Min(MinY, point.Y);
                MinZ = Math.Min(MinZ, point.Z);
                MaxX = Math.Max(MaxX, point.X);
                MaxY = Math.Max(MaxY, point.Y);
                MaxZ = Math.Max(MaxZ, point.Z);
            }

            public static Bounds3Meters FromPoints(IEnumerable<Point3Meters> points)
            {
                var bounds = new Bounds3Meters();
                foreach (Point3Meters point in points)
                {
                    bounds.Include(point);
                }
                return bounds;
            }

            public double DistanceTo(Bounds3Meters other)
            {
                if (!IsValid || other == null || !other.IsValid)
                {
                    return double.PositiveInfinity;
                }

                double dx = IntervalGap(MinX, MaxX, other.MinX, other.MaxX);
                double dy = IntervalGap(MinY, MaxY, other.MinY, other.MaxY);
                double dz = IntervalGap(MinZ, MaxZ, other.MinZ, other.MaxZ);
                return Math.Sqrt(dx * dx + dy * dy + dz * dz);
            }

            public double CenterDistanceTo(Bounds3Meters other)
            {
                if (!IsValid || other == null || !other.IsValid)
                {
                    return double.PositiveInfinity;
                }

                Point3Meters a = Center;
                Point3Meters b = other.Center;
                double dx = a.X - b.X;
                double dy = a.Y - b.Y;
                double dz = a.Z - b.Z;
                return Math.Sqrt(dx * dx + dy * dy + dz * dz);
            }

            private static double IntervalGap(double aMin, double aMax, double bMin, double bMax)
            {
                if (aMax < bMin)
                {
                    return bMin - aMax;
                }
                if (bMax < aMin)
                {
                    return aMin - bMax;
                }
                return 0.0;
            }
        }

        private sealed class BodyOdLoopCandidate
        {
            public object[] Edges = Array.Empty<object>();
            public Bounds3Meters Bounds;
            public bool IsOuterLoop;
            public double BBoxDistanceMeters;
            public double CenterDistanceMeters;
            public double ScoreMeters;
            public double CenterlineFitRatio;
            public double MaxCenterlineRadiusErrorMeters;
        }

        private sealed class BodyOdLoopScanResult
        {
            public int BodyCount;
            public int FaceCount;
            public int OdFaceCount;
            public int LoopCount;
            public int InnerLoopCount;
            public int CandidateLoopCount;
            public int RejectedByCenterlineFitCount;
            public int MatchedLoopCount;
            public double BestScoreMeters = double.PositiveInfinity;
            public string Warning = "";
            public readonly List<BodyOdLoopCandidate> Matches = new List<BodyOdLoopCandidate>();
        }

        private BodyOdLoopScanResult ScanBodyOdBoundaryLoops(ModelDoc2 model, dynamic notchFeature, double outerRadiusMeters)
        {
            var result = new BodyOdLoopScanResult();
            try
            {
                Bounds3Meters featureBounds = CollectFeatureBounds(notchFeature);
                if (featureBounds == null || !featureBounds.IsValid)
                {
                    result.Warning = "featureBoundsUnavailable";
                    return result;
                }

                PartDoc part = model as PartDoc;
                if (part == null)
                {
                    result.Warning = "activeDocumentIsNotPartDoc";
                    return result;
                }

                double matchTolerance = Math.Max(outerRadiusMeters * 0.5, 0.004);
                foreach (dynamic body in ToObjectArray(part.GetBodies2((int)swBodyType_e.swSolidBody, false)))
                {
                    result.BodyCount++;
                    foreach (dynamic face in ToObjectArray(body.GetFaces()))
                    {
                        result.FaceCount++;
                        if (!FaceIsOuterCylinder(face, outerRadiusMeters))
                        {
                            continue;
                        }

                        result.OdFaceCount++;
                        foreach (dynamic loopObj in ToObjectArray(face.GetLoops()))
                        {
                            result.LoopCount++;
                            bool isOuterLoop = IsOuterLoop(loopObj);
                            if (!isOuterLoop)
                            {
                                result.InnerLoopCount++;
                            }

                            object[] loopEdges = ToObjectArray(loopObj.GetEdges());
                            if (isOuterLoop || loopEdges.Length == 0)
                            {
                                continue;
                            }

                            List<Point3Meters> loopPoints = SampleEdgesMeters(loopEdges, OdEdgeSampleCount);
                            Bounds3Meters loopBounds = Bounds3Meters.FromPoints(loopPoints);
                            if (!loopBounds.IsValid)
                            {
                                continue;
                            }

                            double maxRadiusError = 0.0;
                            double centerlineFitRatio = CenterlineOdFitRatio(loopPoints, outerRadiusMeters, out maxRadiusError);
                            if (centerlineFitRatio < 0.85)
                            {
                                result.RejectedByCenterlineFitCount++;
                                continue;
                            }

                            double bboxDistance = loopBounds.DistanceTo(featureBounds);
                            double centerDistance = loopBounds.CenterDistanceTo(featureBounds);
                            double score = bboxDistance + centerDistance * 0.05;
                            result.CandidateLoopCount++;
                            result.BestScoreMeters = Math.Min(result.BestScoreMeters, score);

                            if (bboxDistance <= matchTolerance)
                            {
                                result.Matches.Add(new BodyOdLoopCandidate
                                {
                                    Edges = loopEdges,
                                    Bounds = loopBounds,
                                    IsOuterLoop = isOuterLoop,
                                    BBoxDistanceMeters = bboxDistance,
                                    CenterDistanceMeters = centerDistance,
                                    ScoreMeters = score,
                                    CenterlineFitRatio = centerlineFitRatio,
                                    MaxCenterlineRadiusErrorMeters = maxRadiusError
                                });
                            }
                        }
                    }
                }

                result.Matches.Sort((a, b) => a.ScoreMeters.CompareTo(b.ScoreMeters));
                result.MatchedLoopCount = result.Matches.Count;
                if (result.MatchedLoopCount == 0 && string.IsNullOrEmpty(result.Warning))
                {
                    result.Warning = "noBodyOdInnerLoopMatchedFeatureBounds";
                }
                return result;
            }
            catch (Exception ex)
            {
                result.Warning = ex.GetType().Name + ": " + ex.Message;
                return result;
            }
        }

        private string BodyOdBoundaryLoopsJson(BodyOdLoopScanResult scan, string exportFeatureName, string indent)
        {
            if (scan == null || scan.Matches.Count == 0)
            {
                return "";
            }

            var json = new StringBuilder();
            int loopId = 1;
            foreach (BodyOdLoopCandidate match in scan.Matches)
            {
                AppendBodyOdBoundaryLoopJson(json, exportFeatureName, loopId++, match, indent);
            }
            if (json.Length > 0)
            {
                json.AppendLine();
            }
            return json.ToString();
        }

        private string BodyOdScanDiagnosticsJson(BodyOdLoopScanResult scan)
        {
            if (scan == null)
            {
                return "{\"attempted\":false}";
            }

            return "{"
                + "\"attempted\":true"
                + ",\"bodyCount\":" + scan.BodyCount
                + ",\"faceCount\":" + scan.FaceCount
                + ",\"odFaceCount\":" + scan.OdFaceCount
                + ",\"loopCount\":" + scan.LoopCount
                + ",\"innerLoopCount\":" + scan.InnerLoopCount
                + ",\"candidateLoopCount\":" + scan.CandidateLoopCount
                + ",\"rejectedByCenterlineFitCount\":" + scan.RejectedByCenterlineFitCount
                + ",\"matchedLoopCount\":" + scan.MatchedLoopCount
                + ",\"bestScoreMm\":" + (double.IsInfinity(scan.BestScoreMeters) ? "null" : Fmt(Mm(scan.BestScoreMeters)))
                + ",\"warning\":\"" + JsonEscape(scan.Warning) + "\""
                + "}";
        }

        private void AppendBodyOdBoundaryLoopJson(StringBuilder json, string featureName, int loopId, BodyOdLoopCandidate match, string indent)
        {
            if (json.Length > 0)
            {
                json.AppendLine(",");
            }
            json.AppendLine($"{indent}{{");
            json.AppendLine($"{indent}  \"id\": \"{JsonEscape(featureName + "_body_od_loop_" + loopId)}\",");
            json.AppendLine($"{indent}  \"extraction\": \"bodyOdFaceInnerLoop\",");
            json.AppendLine($"{indent}  \"matchScoreMm\": {Fmt(Mm(match.ScoreMeters))},");
            json.AppendLine($"{indent}  \"bboxDistanceMm\": {Fmt(Mm(match.BBoxDistanceMeters))},");
            json.AppendLine($"{indent}  \"centerDistanceMm\": {Fmt(Mm(match.CenterDistanceMeters))},");
            json.AppendLine($"{indent}  \"centerlineFitRatio\": {Fmt(match.CenterlineFitRatio)},");
            json.AppendLine($"{indent}  \"maxCenterlineRadiusErrorMm\": {Fmt(Mm(match.MaxCenterlineRadiusErrorMeters))},");
            json.AppendLine($"{indent}  \"points\": [");
            json.Append(BoundaryEdgesPointsJson(match.Edges, indent + "    ", OdEdgeSampleCount));
            json.AppendLine($"{indent}  ]");
            json.Append($"{indent}}}");
        }

        private Bounds3Meters CollectFeatureBounds(dynamic notchFeature)
        {
            var points = new List<Point3Meters>();
            foreach (dynamic face in ToObjectArray(notchFeature.GetFaces()))
            {
                object[] loops = ToObjectArray(face.GetLoops());
                if (loops.Length > 0)
                {
                    foreach (dynamic loopObj in loops)
                    {
                        points.AddRange(SampleEdgesMeters(ToObjectArray(loopObj.GetEdges()), EdgeSampleCount));
                    }
                }
                else
                {
                    points.AddRange(SampleEdgesMeters(ToObjectArray(face.GetEdges()), EdgeSampleCount));
                }
            }
            return Bounds3Meters.FromPoints(points);
        }

        private List<Point3Meters> SampleEdgesMeters(object[] edges, int sampleCount)
        {
            var points = new List<Point3Meters>();
            foreach (dynamic edge in edges)
            {
                points.AddRange(SampleEdgeMeters(edge, sampleCount));
            }
            return points;
        }

        private List<Point3Meters> SampleEdgeMeters(dynamic edge, int sampleCount)
        {
            var points = new List<Point3Meters>();
            try
            {
                dynamic curve = edge.GetCurve();
                object[] parameters = ToObjectArray(edge.GetCurveParams2());
                if (curve != null && parameters.Length >= 8)
                {
                    double firstParam = Convert.ToDouble(parameters[6], CultureInfo.InvariantCulture);
                    double lastParam = Convert.ToDouble(parameters[7], CultureInfo.InvariantCulture);
                    int actualSampleCount = BoundaryEdgeSampleCount(curve, firstParam, lastParam, sampleCount);
                    for (int i = 0; i <= actualSampleCount; i++)
                    {
                        double t = firstParam + (lastParam - firstParam) * i / actualSampleCount;
                        object[] evaluated = ToObjectArray(curve.Evaluate2(t, 0));
                        if (evaluated.Length >= 3)
                        {
                            points.Add(new Point3Meters
                            {
                                X = ToDouble(evaluated[0]),
                                Y = ToDouble(evaluated[1]),
                                Z = ToDouble(evaluated[2])
                            });
                        }
                    }
                    if (points.Count > 0)
                    {
                        return points;
                    }
                }
            }
            catch
            {
            }

            try
            {
                dynamic startVertex = edge.GetStartVertex();
                dynamic endVertex = edge.GetEndVertex();
                if (startVertex != null)
                {
                    object[] sp = ToObjectArray(startVertex.GetPoint());
                    if (sp.Length >= 3)
                    {
                        points.Add(new Point3Meters { X = ToDouble(sp[0]), Y = ToDouble(sp[1]), Z = ToDouble(sp[2]) });
                    }
                }
                if (endVertex != null)
                {
                    object[] ep = ToObjectArray(endVertex.GetPoint());
                    if (ep.Length >= 3)
                    {
                        points.Add(new Point3Meters { X = ToDouble(ep[0]), Y = ToDouble(ep[1]), Z = ToDouble(ep[2]) });
                    }
                }
            }
            catch
            {
            }
            return points;
        }

        private bool IsOuterLoop(dynamic loopObj)
        {
            try
            {
                return Convert.ToBoolean(loopObj.IsOuter(), CultureInfo.InvariantCulture);
            }
            catch
            {
                return false;
            }
        }

        private double CenterlineOdFitRatio(List<Point3Meters> points, double outerRadiusMeters, out double maxRadiusError)
        {
            maxRadiusError = 0.0;
            if (points == null || points.Count == 0 || _centerlineAxisSamples.Count < 2)
            {
                return 1.0;
            }

            int fitCount = 0;
            double tolerance = Math.Max(outerRadiusMeters * 0.18, 0.0025);
            foreach (Point3Meters point in points)
            {
                double distance = DistanceToCenterlineAxis(point);
                if (double.IsInfinity(distance))
                {
                    continue;
                }

                double error = Math.Abs(distance - outerRadiusMeters);
                maxRadiusError = Math.Max(maxRadiusError, error);
                if (error <= tolerance)
                {
                    fitCount++;
                }
            }
            return (double)fitCount / points.Count;
        }

        private double DistanceToCenterlineAxis(Point3Meters point)
        {
            double best = double.PositiveInfinity;
            for (int i = 0; i + 1 < _centerlineAxisSamples.Count; i++)
            {
                best = Math.Min(best, DistancePointToSegment(point, _centerlineAxisSamples[i], _centerlineAxisSamples[i + 1]));
            }
            return best;
        }

        private static double DistancePointToSegment(Point3Meters p, Point3Meters a, Point3Meters b)
        {
            double vx = b.X - a.X;
            double vy = b.Y - a.Y;
            double vz = b.Z - a.Z;
            double wx = p.X - a.X;
            double wy = p.Y - a.Y;
            double wz = p.Z - a.Z;
            double len2 = vx * vx + vy * vy + vz * vz;
            if (len2 < 1.0e-18)
            {
                return Distance(p, a);
            }

            double t = (wx * vx + wy * vy + wz * vz) / len2;
            t = Math.Max(0.0, Math.Min(1.0, t));
            return Distance(
                p,
                new Point3Meters
                {
                    X = a.X + vx * t,
                    Y = a.Y + vy * t,
                    Z = a.Z + vz * t
                });
        }

        private static double Distance(Point3Meters a, Point3Meters b)
        {
            double dx = a.X - b.X;
            double dy = a.Y - b.Y;
            double dz = a.Z - b.Z;
            return Math.Sqrt(dx * dx + dy * dy + dz * dz);
        }

        private object[] FilterOdAdjacentEdges(object[] edges, double outerRadiusMeters)
        {
            var selected = new System.Collections.Generic.List<object>();
            foreach (object edge in edges)
            {
                if (EdgeTouchesOuterCylinder(edge, outerRadiusMeters))
                {
                    selected.Add(edge);
                }
            }
            return selected.ToArray();
        }

        private bool EdgeTouchesOuterCylinder(dynamic edge, double outerRadiusMeters)
        {
            try
            {
                foreach (dynamic face in ToObjectArray(edge.GetTwoAdjacentFaces2()))
                {
                    if (FaceIsOuterCylinder(face, outerRadiusMeters))
                    {
                        return true;
                    }
                }
            }
            catch
            {
            }
            return false;
        }

        private bool FaceIsOuterCylinder(dynamic face, double outerRadiusMeters)
        {
            return TryGetCylinderRadius(face, out double radius) &&
                   Math.Abs(radius - outerRadiusMeters) <= OdRadiusToleranceMeters;
        }

        private bool TryGetCylinderRadius(dynamic face, out double radius)
        {
            radius = 0.0;
            try
            {
                dynamic surface = face.GetSurface();
                if (surface == null || !surface.IsCylinder())
                {
                    return false;
                }

                object[] parameters = ReadCylinderParams(surface);
                if (parameters.Length < 7)
                {
                    return false;
                }

                radius = Convert.ToDouble(parameters[6], CultureInfo.InvariantCulture);
                return true;
            }
            catch
            {
                return false;
            }
        }

        private static object[] ReadCylinderParams(dynamic surface)
        {
            try
            {
                return ToObjectArray(surface.CylinderParams);
            }
            catch
            {
            }

            try
            {
                return ToObjectArray(surface.get_CylinderParams());
            }
            catch
            {
                return Array.Empty<object>();
            }
        }

        private void AppendOdBoundaryLoopJson(StringBuilder json, string featureName, int loopId, object[] edges, string indent)
        {
            if (json.Length > 0)
            {
                json.AppendLine(",");
            }
            json.AppendLine($"{indent}{{");
            json.AppendLine($"{indent}  \"id\": \"{JsonEscape(featureName + "_od_loop_" + loopId)}\",");
            json.AppendLine($"{indent}  \"extraction\": \"odAdjacentFaceLoop\",");
            json.AppendLine($"{indent}  \"points\": [");
            json.Append(BoundaryEdgesPointsJson(edges, indent + "    ", OdEdgeSampleCount));
            json.AppendLine($"{indent}  ]");
            json.Append($"{indent}}}");
        }

        private void AppendAffectedOdBoundaryLoopJson(StringBuilder json, string featureName, int loopId, object[] edges, string indent)
        {
            if (json.Length > 0)
            {
                json.AppendLine(",");
            }
            json.AppendLine($"{indent}{{");
            json.AppendLine($"{indent}  \"id\": \"{JsonEscape(featureName + "_affected_od_loop_" + loopId)}\",");
            json.AppendLine($"{indent}  \"extraction\": \"affectedOdFaceInnerLoop\",");
            json.AppendLine($"{indent}  \"points\": [");
            json.Append(BoundaryEdgesPointsJson(edges, indent + "    ", OdEdgeSampleCount));
            json.AppendLine($"{indent}  ]");
            json.Append($"{indent}}}");
        }

        private void AppendBoundaryLoopJson(StringBuilder json, string featureName, int loopId, object[] edges, string indent)
        {
            if (json.Length > 0)
            {
                json.AppendLine(",");
            }
            json.AppendLine($"{indent}{{");
            json.AppendLine($"{indent}  \"id\": \"{JsonEscape(featureName + "_loop_" + loopId)}\",");
            json.AppendLine($"{indent}  \"extraction\": \"featureFaceLoop\",");
            json.AppendLine($"{indent}  \"points\": [");
            json.Append(BoundaryEdgesPointsJson(edges, indent + "    "));
            json.AppendLine($"{indent}  ]");
            json.Append($"{indent}}}");
        }

        private string BoundaryEdgesPointsJson(object[] edges, string indent)
        {
            return BoundaryEdgesPointsJson(edges, indent, EdgeSampleCount);
        }

        private string BoundaryEdgesPointsJson(object[] edges, string indent, int sampleCount)
        {
            var json = new StringBuilder();
            foreach (EdgeTraversal traversal in OrderLoopEdges(edges))
            {
                string edgeJson = EdgeSamplePointsJson(traversal.Edge, indent, json.Length > 0, sampleCount, traversal.Reversed);
                if (!string.IsNullOrEmpty(edgeJson))
                {
                    json.Append(edgeJson);
                }
            }
            json.AppendLine();
            return json.ToString();
        }

        private string EdgeSamplePointsJson(dynamic edge, string indent, bool prefixComma)
        {
            return EdgeSamplePointsJson(edge, indent, prefixComma, EdgeSampleCount);
        }

        private string EdgeSamplePointsJson(dynamic edge, string indent, bool prefixComma, int sampleCount)
        {
            return EdgeSamplePointsJson(edge, indent, prefixComma, sampleCount, false);
        }

        private string EdgeSamplePointsJson(dynamic edge, string indent, bool prefixComma, int sampleCount, bool reversed)
        {
            try
            {
                dynamic curve = edge.GetCurve();
                object[] parameters = ToObjectArray(edge.GetCurveParams2());
                if (curve == null || parameters.Length < 8)
                {
                    return EdgeVertexPointsJson(edge, indent, prefixComma);
                }

                double firstParam = Convert.ToDouble(parameters[6], CultureInfo.InvariantCulture);
                double lastParam = Convert.ToDouble(parameters[7], CultureInfo.InvariantCulture);
                int actualSampleCount = BoundaryEdgeSampleCount(curve, firstParam, lastParam, sampleCount);
                var json = new StringBuilder();

                for (int i = 0; i <= actualSampleCount; i++)
                {
                    int sampleIndex = reversed ? actualSampleCount - i : i;
                    double t = firstParam + (lastParam - firstParam) * sampleIndex / actualSampleCount;
                    object[] evaluated = ToObjectArray(curve.Evaluate2(t, 0));
                    if (evaluated.Length >= 3)
                    {
                        if (prefixComma || json.Length > 0)
                        {
                            json.AppendLine(",");
                        }
                        json.Append(indent);
                        json.Append(PointCoordsJson(ToDouble(evaluated[0]), ToDouble(evaluated[1]), ToDouble(evaluated[2])));
                    }
                }
                return json.ToString();
            }
            catch
            {
                return EdgeVertexPointsJson(edge, indent, prefixComma, reversed);
            }
        }

        private List<EdgeTraversal> OrderLoopEdges(object[] edges)
        {
            var unordered = new List<EdgeTraversal>();
            foreach (object edge in edges)
            {
                unordered.Add(new EdgeTraversal { Edge = edge, Reversed = false });
            }
            if (unordered.Count <= 1)
            {
                return unordered;
            }

            var ordered = new List<EdgeTraversal>();
            var used = new bool[unordered.Count];
            ordered.Add(unordered[0]);
            used[0] = true;

            Point3Meters currentEnd = TryGetEdgeVertexPoint(unordered[0].Edge, false);
            for (int step = 1; step < unordered.Count && currentEnd != null; ++step)
            {
                int bestIndex = -1;
                bool bestReversed = false;
                double bestDistance = double.PositiveInfinity;
                for (int i = 0; i < unordered.Count; ++i)
                {
                    if (used[i])
                    {
                        continue;
                    }
                    Point3Meters start = TryGetEdgeVertexPoint(unordered[i].Edge, true);
                    Point3Meters end = TryGetEdgeVertexPoint(unordered[i].Edge, false);
                    if (start != null)
                    {
                        double d = DistanceMeters(currentEnd, start);
                        if (d < bestDistance)
                        {
                            bestDistance = d;
                            bestIndex = i;
                            bestReversed = false;
                        }
                    }
                    if (end != null)
                    {
                        double d = DistanceMeters(currentEnd, end);
                        if (d < bestDistance)
                        {
                            bestDistance = d;
                            bestIndex = i;
                            bestReversed = true;
                        }
                    }
                }

                if (bestIndex < 0 || bestDistance > 0.002)
                {
                    break;
                }

                used[bestIndex] = true;
                ordered.Add(new EdgeTraversal { Edge = unordered[bestIndex].Edge, Reversed = bestReversed });
                currentEnd = TryGetEdgeVertexPoint(unordered[bestIndex].Edge, bestReversed);
            }

            for (int i = 0; i < unordered.Count; ++i)
            {
                if (!used[i])
                {
                    ordered.Add(unordered[i]);
                }
            }
            return ordered;
        }

        private Point3Meters TryGetEdgeVertexPoint(dynamic edge, bool start)
        {
            try
            {
                dynamic vertex = start ? edge.GetStartVertex() : edge.GetEndVertex();
                if (vertex != null)
                {
                    object[] point = ToObjectArray(vertex.GetPoint());
                    if (point.Length >= 3)
                    {
                        return new Point3Meters { X = ToDouble(point[0]), Y = ToDouble(point[1]), Z = ToDouble(point[2]) };
                    }
                }
            }
            catch
            {
            }

            try
            {
                dynamic curve = edge.GetCurve();
                object[] parameters = ToObjectArray(edge.GetCurveParams2());
                if (curve == null || parameters.Length < 8)
                {
                    return null;
                }

                double firstParam = Convert.ToDouble(parameters[6], CultureInfo.InvariantCulture);
                double lastParam = Convert.ToDouble(parameters[7], CultureInfo.InvariantCulture);
                return EvaluateCurvePoint(curve, start ? firstParam : lastParam);
            }
            catch
            {
                return null;
            }
        }

        private int BoundaryEdgeSampleCount(dynamic curve, double firstParam, double lastParam, int requestedSampleCount)
        {
            try
            {
                Point3Meters startPoint = EvaluateCurvePoint(curve, firstParam);
                Point3Meters quarterPoint = EvaluateCurvePoint(curve, firstParam + (lastParam - firstParam) * 0.25);
                Point3Meters midPoint = EvaluateCurvePoint(curve, firstParam + (lastParam - firstParam) * 0.5);
                Point3Meters threeQuarterPoint = EvaluateCurvePoint(curve, firstParam + (lastParam - firstParam) * 0.75);
                Point3Meters endPoint = EvaluateCurvePoint(curve, lastParam);

                double chordMeters = DistanceMeters(startPoint, endPoint);
                double deviationMeters = PointToLineDeviationMeters(midPoint, startPoint, endPoint);
                deviationMeters = Math.Max(deviationMeters, PointToLineDeviationMeters(quarterPoint, startPoint, endPoint));
                deviationMeters = Math.Max(deviationMeters, PointToLineDeviationMeters(threeQuarterPoint, startPoint, endPoint));

                // Keep true line/polygon edges light so hex/slot corners stay sharp; sample curved edges densely.
                if (deviationMeters <= 0.000025)
                {
                    return 1;
                }

                if (chordMeters <= 0.000001)
                {
                    return Math.Max(128, requestedSampleCount);
                }

                int curvedCount = ClampInt((int)Math.Ceiling(Mm(chordMeters) / 0.5), 48, 192);
                return Math.Max(curvedCount, requestedSampleCount);
            }
            catch
            {
                return Math.Max(96, requestedSampleCount);
            }
        }

        private Point3Meters EvaluateCurvePoint(dynamic curve, double parameter)
        {
            object[] evaluated = ToObjectArray(curve.Evaluate2(parameter, 0));
            if (evaluated.Length < 3)
            {
                throw new InvalidOperationException("Curve evaluation did not return XYZ coordinates.");
            }

            return new Point3Meters
            {
                X = ToDouble(evaluated[0]),
                Y = ToDouble(evaluated[1]),
                Z = ToDouble(evaluated[2])
            };
        }

        private static double DistanceMeters(Point3Meters a, Point3Meters b)
        {
            double dx = a.X - b.X;
            double dy = a.Y - b.Y;
            double dz = a.Z - b.Z;
            return Math.Sqrt(dx * dx + dy * dy + dz * dz);
        }

        private static double PointToLineDeviationMeters(Point3Meters point, Point3Meters start, Point3Meters end)
        {
            double vx = end.X - start.X;
            double vy = end.Y - start.Y;
            double vz = end.Z - start.Z;
            double wx = point.X - start.X;
            double wy = point.Y - start.Y;
            double wz = point.Z - start.Z;

            double vv = vx * vx + vy * vy + vz * vz;
            if (vv <= 0.000000000001)
            {
                return Math.Sqrt(wx * wx + wy * wy + wz * wz);
            }

            double t = (wx * vx + wy * vy + wz * vz) / vv;
            if (t < 0.0)
            {
                t = 0.0;
            }
            else if (t > 1.0)
            {
                t = 1.0;
            }

            double cx = start.X + t * vx;
            double cy = start.Y + t * vy;
            double cz = start.Z + t * vz;
            double dx = point.X - cx;
            double dy = point.Y - cy;
            double dz = point.Z - cz;
            return Math.Sqrt(dx * dx + dy * dy + dz * dz);
        }

        private static int ClampInt(int value, int minValue, int maxValue)
        {
            if (value < minValue)
            {
                return minValue;
            }
            if (value > maxValue)
            {
                return maxValue;
            }
            return value;
        }

        private string EdgeVertexPointsJson(dynamic edge, string indent, bool prefixComma)
        {
            return EdgeVertexPointsJson(edge, indent, prefixComma, false);
        }

        private string EdgeVertexPointsJson(dynamic edge, string indent, bool prefixComma, bool reversed)
        {
            try
            {
                var json = new StringBuilder();
                dynamic startVertex = edge.GetStartVertex();
                dynamic endVertex = edge.GetEndVertex();
                dynamic firstVertex = reversed ? endVertex : startVertex;
                dynamic secondVertex = reversed ? startVertex : endVertex;
                if (firstVertex != null)
                {
                    object[] sp = ToObjectArray(firstVertex.GetPoint());
                    if (sp.Length >= 3)
                    {
                        if (prefixComma)
                        {
                            json.AppendLine(",");
                        }
                        json.Append(indent);
                        json.Append(PointCoordsJson(ToDouble(sp[0]), ToDouble(sp[1]), ToDouble(sp[2])));
                    }
                }
                if (secondVertex != null)
                {
                    object[] ep = ToObjectArray(secondVertex.GetPoint());
                    if (ep.Length >= 3)
                    {
                        if (prefixComma || json.Length > 0)
                        {
                            json.AppendLine(",");
                        }
                        json.Append(indent);
                        json.Append(PointCoordsJson(ToDouble(ep[0]), ToDouble(ep[1]), ToDouble(ep[2])));
                    }
                }
                return json.ToString();
            }
            catch
            {
                return "";
            }
        }

        private string ReadSketchSegmentsJson(dynamic sketchFeature)
        {
            return ReadSketchSegmentsJsonWithIndent(sketchFeature, "    ", "TubeCenterline sketch", true, true);
        }

        private string ReadSketchSegmentsJsonWithIndent(
            dynamic sketchFeature,
            string indent,
            string contextLabel,
            bool updateCenterlineCount,
            bool captureCenterline = false)
        {
            dynamic sketch = sketchFeature.GetSpecificFeature2();
            if (sketch == null)
            {
                throw new InvalidOperationException($"Feature '{sketchFeature.Name}' is not a sketch.");
            }

            object[] segments = ToObjectArray(sketch.GetSketchSegments());
            if (segments.Length == 0)
            {
                throw new InvalidOperationException($"Sketch '{sketchFeature.Name}' has no segments.");
            }

            var json = new StringBuilder();
            int exported = 0;
            for (int i = 0; i < segments.Length; i++)
            {
                if (captureCenterline)
                {
                    CaptureCenterlineAxisSamples(segments[i]);
                }
                string segmentJson = SketchSegmentJsonList(segments[i], (string)sketchFeature.Name, i, indent, contextLabel, null);
                if (!string.IsNullOrEmpty(segmentJson))
                {
                    if (json.Length > 0)
                    {
                        json.AppendLine(",");
                    }
                    json.Append(segmentJson);
                    exported += CountJsonObjects(segmentJson);
                }
            }

            if (json.Length == 0)
            {
                throw new InvalidOperationException($"Sketch '{sketchFeature.Name}' has no exportable line/arc/spline segments.");
            }
            if (updateCenterlineCount)
            {
                _lastCenterlineSegmentCount = exported;
            }
            json.AppendLine();
            return json.ToString();
        }

        private string TryReadSketchSegmentsJsonWithIndent(dynamic sketchFeature, string indent, string contextLabel, bool updateCenterlineCount, out string warning)
        {
            warning = "";
            try
            {
                return ReadSketchSegmentsJsonWithIndent(sketchFeature, indent, contextLabel, updateCenterlineCount);
            }
            catch (Exception ex)
            {
                string sketchName = "";
                try
                {
                    sketchName = (string)sketchFeature.Name;
                }
                catch
                {
                    sketchName = "<unknown>";
                }

                warning = $"{contextLabel} '{sketchName}' was not exported: {ex.GetType().Name}: {ex.Message}";
                return "";
            }
        }

        private string SketchSegmentJsonList(
            object segment,
            string sketchName,
            int segmentIndex,
            string indent,
            string contextLabel,
            MathTransform sketchToModel)
        {
            dynamic s = segment;
            if (LooksLikeArc(s))
            {
                return indent + SketchArcJson(s, sketchToModel);
            }
            string splineJson = TrySketchSplinePolylineJson(s, sketchName, segmentIndex, indent, contextLabel, sketchToModel);
            if (!string.IsNullOrEmpty(splineJson))
            {
                return splineJson;
            }
            return UnsupportedSegmentFallbackJson(s, sketchName, segmentIndex, indent, contextLabel, sketchToModel);
        }

        private void CaptureCenterlineAxisSamples(object segment)
        {
            dynamic s = segment;
            try
            {
                if (LooksLikeArc(s))
                {
                    CaptureCenterlineArcSamples(s);
                    return;
                }

                dynamic sp = s.GetStartPoint2();
                dynamic ep = s.GetEndPoint2();
                if (sp != null && ep != null && !SketchPointsClose(sp, ep))
                {
                    AppendCenterlineAxisPoint(new Point3Meters { X = (double)sp.X, Y = (double)sp.Y, Z = (double)sp.Z });
                    AppendCenterlineAxisPoint(new Point3Meters { X = (double)ep.X, Y = (double)ep.Y, Z = (double)ep.Z });
                }
            }
            catch
            {
                // Centerline samples are diagnostic/filter support; JSON export remains authoritative.
            }
        }

        private void CaptureCenterlineArcSamples(dynamic arc)
        {
            dynamic cp = arc.GetCenterPoint2();
            double radius = arc.GetRadius();
            if (cp == null || radius <= 0.0)
            {
                return;
            }

            dynamic sp = arc.GetStartPoint2();
            dynamic ep = arc.GetEndPoint2();
            if (sp == null || ep == null || PointsCloseMeters((double)sp.X, (double)sp.Y, (double)sp.Z, (double)ep.X, (double)ep.Y, (double)ep.Z))
            {
                for (int i = 0; i <= 64; i++)
                {
                    double angle = 2.0 * Math.PI * i / 64.0;
                    AppendCenterlineAxisPoint(new Point3Meters
                    {
                        X = (double)cp.X + radius * Math.Cos(angle),
                        Y = (double)cp.Y + radius * Math.Sin(angle),
                        Z = (double)cp.Z
                    });
                }
                return;
            }

            double startAngle = Math.Atan2((double)sp.Y - (double)cp.Y, (double)sp.X - (double)cp.X);
            double endAngle = Math.Atan2((double)ep.Y - (double)cp.Y, (double)ep.X - (double)cp.X);
            double sweep = NormalizeSignedAngle(endAngle - startAngle);
            for (int i = 0; i <= 32; i++)
            {
                double angle = startAngle + sweep * i / 32.0;
                AppendCenterlineAxisPoint(new Point3Meters
                {
                    X = (double)cp.X + radius * Math.Cos(angle),
                    Y = (double)cp.Y + radius * Math.Sin(angle),
                    Z = (double)cp.Z
                });
            }
        }

        private void AppendCenterlineAxisPoint(Point3Meters point)
        {
            if (_centerlineAxisSamples.Count > 0 && Distance(_centerlineAxisSamples[_centerlineAxisSamples.Count - 1], point) <= 1.0e-9)
            {
                return;
            }
            _centerlineAxisSamples.Add(point);
        }

        private static double NormalizeSignedAngle(double angle)
        {
            while (angle <= -Math.PI)
            {
                angle += 2.0 * Math.PI;
            }
            while (angle > Math.PI)
            {
                angle -= 2.0 * Math.PI;
            }
            return angle;
        }

        private bool LooksLikeArc(dynamic segment)
        {
            try
            {
                dynamic center = segment.GetCenterPoint2();
                double radius = segment.GetRadius();
                return center != null && radius > 0.0;
            }
            catch
            {
                return false;
            }
        }

        private string TrySketchSplinePolylineJson(
            dynamic spline,
            string sketchName,
            int segmentIndex,
            string indent,
            string contextLabel,
            MathTransform sketchToModel)
        {
            try
            {
                object[] points = ToObjectArray(spline.GetPoints2());
                if (points.Length < 2)
                {
                    return "";
                }

                var json = new StringBuilder();
                for (int i = 0; i + 1 < points.Length; i++)
                {
                    if (!SketchPointsClose(points[i], points[i + 1]))
                    {
                        if (json.Length > 0)
                        {
                            json.AppendLine(",");
                        }
                        json.Append(indent);
                        json.Append(SketchLineJsonFromPoints(points[i], points[i + 1], sketchToModel));
                    }
                }
                if (json.Length == 0)
                {
                    return "";
                }
                AppendCenterlineWarning($"{contextLabel} '{sketchName}' segment {segmentIndex} is a spline; exported as {points.Length - 1} line chords.");
                return json.ToString();
            }
            catch
            {
                return "";
            }
        }

        private string UnsupportedSegmentFallbackJson(
            dynamic segment,
            string sketchName,
            int segmentIndex,
            string indent,
            string contextLabel,
            MathTransform sketchToModel)
        {
            try
            {
                dynamic sp = segment.GetStartPoint2();
                dynamic ep = segment.GetEndPoint2();
                if (sp == null || ep == null || SketchPointsClose(sp, ep))
                {
                    AppendCenterlineWarning($"{contextLabel} '{sketchName}' skipped zero-length unsupported segment {segmentIndex}.");
                    return "";
                }
                return indent + SketchLineJsonFromPoints(sp, ep, sketchToModel);
            }
            catch
            {
                throw new InvalidOperationException($"Unsupported {contextLabel} segment at index {segmentIndex}. Use line/arc geometry, or convert this segment to a spline with fit points so the add-in can chord it.");
            }
        }

        private string SketchArcJson(dynamic arc, MathTransform sketchToModel)
        {
            dynamic sp = arc.GetStartPoint2();
            dynamic ep = arc.GetEndPoint2();
            dynamic cp = arc.GetCenterPoint2();
            double radius = arc.GetRadius();
            if (cp == null || radius <= 0.0)
            {
                throw new InvalidOperationException("Arc segment has no center point or radius.");
            }
            if (sp == null || ep == null)
            {
                return $"{{\"type\":\"circle\",\"center\":{SketchPointJson(cp, sketchToModel)},\"normal\":[0,0,1],\"radiusMm\":{Fmt(Mm(radius))}}}";
            }
            if (PointsCloseMeters((double)sp.X, (double)sp.Y, (double)sp.Z, (double)ep.X, (double)ep.Y, (double)ep.Z))
            {
                return $"{{\"type\":\"circle\",\"center\":{SketchPointJson(cp, sketchToModel)},\"normal\":[0,0,1],\"radiusMm\":{Fmt(Mm((double)arc.GetRadius()))}}}";
            }

            double[] startVec = UnitVector((double)sp.X - (double)cp.X, (double)sp.Y - (double)cp.Y, (double)sp.Z - (double)cp.Z);
            double[] endVec = UnitVector((double)ep.X - (double)cp.X, (double)ep.Y - (double)cp.Y, (double)ep.Z - (double)cp.Z);
            if (startVec == null || endVec == null)
            {
                throw new InvalidOperationException("Arc segment start/end point is coincident with center point.");
            }

            double[] midVec = UnitVector(startVec[0] + endVec[0], startVec[1] + endVec[1], startVec[2] + endVec[2]);
            double[] normalVec = UnitVector(
                startVec[1] * endVec[2] - startVec[2] * endVec[1],
                startVec[2] * endVec[0] - startVec[0] * endVec[2],
                startVec[0] * endVec[1] - startVec[1] * endVec[0]);
            if (normalVec == null)
            {
                normalVec = new[] { 0.0, 0.0, 1.0 };
            }
            if (midVec == null)
            {
                midVec = PerpendicularVector(startVec, normalVec);
            }
            if (midVec == null)
            {
                midVec = new[] { -startVec[1], startVec[0], 0.0 };
            }

            double midX = (double)cp.X + radius * midVec[0];
            double midY = (double)cp.Y + radius * midVec[1];
            double midZ = (double)cp.Z + radius * midVec[2];
            return $"{{\"type\":\"arc\",\"p1\":{SketchPointJson(sp, sketchToModel)},\"p2\":{PointCoordsJson(midX, midY, midZ, sketchToModel)},\"p3\":{SketchPointJson(ep, sketchToModel)},\"center\":{SketchPointJson(cp, sketchToModel)},\"normal\":[{Fmt(normalVec[0])},{Fmt(normalVec[1])},{Fmt(normalVec[2])}],\"radiusMm\":{Fmt(Mm(radius))}}}";
        }

        private string SketchLineJsonFromPoints(dynamic sp, dynamic ep, MathTransform sketchToModel)
        {
            return $"{{\"type\":\"line\",\"p1\":{SketchPointJson(sp, sketchToModel)},\"p2\":{SketchPointJson(ep, sketchToModel)}}}";
        }

        private string SketchPointJson(dynamic point, MathTransform sketchToModel)
        {
            return PointCoordsJson((double)point.X, (double)point.Y, (double)point.Z, sketchToModel);
        }

        private static string PointCoordsJson(double xMeters, double yMeters, double zMeters)
        {
            return $"[{Fmt(Mm(xMeters))},{Fmt(Mm(yMeters))},{Fmt(Mm(zMeters))}]";
        }

        private string PointCoordsJson(double xMeters, double yMeters, double zMeters, MathTransform sketchToModel)
        {
            Point3Meters point = TransformSketchPointToModel(xMeters, yMeters, zMeters, sketchToModel);
            return PointCoordsJson(point.X, point.Y, point.Z);
        }

        private static MathTransform TryGetSketchToModelTransform(dynamic sketch)
        {
            try
            {
                MathTransform modelToSketch = sketch.ModelToSketchTransform as MathTransform;
                if (modelToSketch == null)
                {
                    return null;
                }
                return modelToSketch.IInverse();
            }
            catch
            {
                return null;
            }
        }

        private Point3Meters TransformSketchPointToModel(
            double xMeters,
            double yMeters,
            double zMeters,
            MathTransform sketchToModel)
        {
            if (sketchToModel == null)
            {
                return new Point3Meters { X = xMeters, Y = yMeters, Z = zMeters };
            }

            try
            {
                dynamic mathUtility = _solidWorksApp.GetMathUtility();
                dynamic mathPoint = mathUtility.CreatePoint(new[] { xMeters, yMeters, zMeters });
                dynamic transformedPoint = mathPoint.MultiplyTransform(sketchToModel);
                object[] coords = ToObjectArray(transformedPoint.ArrayData);
                if (coords.Length >= 3)
                {
                    return new Point3Meters
                    {
                        X = ToDouble(coords[0]),
                        Y = ToDouble(coords[1]),
                        Z = ToDouble(coords[2])
                    };
                }
            }
            catch
            {
            }

            return new Point3Meters { X = xMeters, Y = yMeters, Z = zMeters };
        }

        private int CountValidBoundaryLoops(dynamic notchFeature)
        {
            try
            {
                int count = 0;
                foreach (dynamic face in ToObjectArray(notchFeature.GetFaces()))
                {
                    object[] loops = ToObjectArray(face.GetLoops());
                    if (loops.Length > 0)
                    {
                        foreach (dynamic loopObj in loops)
                        {
                            if (ToObjectArray(loopObj.GetEdges()).Length > 0)
                            {
                                count++;
                            }
                        }
                    }
                    else if (ToObjectArray(face.GetEdges()).Length > 0)
                    {
                        count++;
                    }
                }
                return count;
            }
            catch
            {
                return 0;
            }
        }

        private dynamic FindFirstSketchSubFeature(dynamic feat)
        {
            try
            {
                dynamic subFeat = feat.GetFirstSubFeature();
                while (subFeat != null)
                {
                    if (IsSketchFeature(subFeat))
                    {
                        return subFeat;
                    }
                    dynamic nested = FindFirstSketchSubFeature(subFeat);
                    if (nested != null)
                    {
                        return nested;
                    }
                    subFeat = subFeat.GetNextSubFeature();
                }
            }
            catch
            {
                return null;
            }
            return null;
        }

        private static bool IsSketchFeature(dynamic feat)
        {
            string typeName = SafeFeatureTypeName(feat);
            return StringEquals(typeName, "ProfileFeature") || StringEquals(typeName, "3DProfileFeature");
        }

        private static bool IsTubeNotchFeature(dynamic feat)
        {
            return ((string)feat.Name).StartsWith("TubeNotch_", StringComparison.OrdinalIgnoreCase);
        }

        private static string ExportNotchId(dynamic feat, int autoIndex)
        {
            return IsTubeNotchFeature(feat) ? (string)feat.Name : "AutoNotch_" + autoIndex;
        }

        private static string SafeFeatureTypeName(dynamic feat)
        {
            try
            {
                return feat.GetTypeName2() ?? "";
            }
            catch
            {
                return "";
            }
        }

        private static bool IsExcludedFeatureType(string typeName)
        {
            return StringEquals(typeName, "ProfileFeature") ||
                   StringEquals(typeName, "3DProfileFeature") ||
                   StringEquals(typeName, "RefPlane") ||
                   StringEquals(typeName, "RefAxis") ||
                   StringEquals(typeName, "OriginProfileFeature") ||
                   StringEquals(typeName, "HistoryFolder") ||
                   StringEquals(typeName, "CommentsFolder") ||
                   StringEquals(typeName, "SolidBodyFolder");
        }

        private static bool IsCutLikeFeature(dynamic feat, string typeName)
        {
            string name = feat.Name ?? "";
            return IsTubeNotchFeature(feat) ||
                   typeName.IndexOf("Cut", StringComparison.OrdinalIgnoreCase) >= 0 ||
                   StringEquals(typeName, "ICE") ||
                   name.IndexOf("cut", StringComparison.OrdinalIgnoreCase) >= 0 ||
                   name.IndexOf("notch", StringComparison.OrdinalIgnoreCase) >= 0;
        }

        private void AppendCenterlineWarning(string message)
        {
            if (_centerlineWarnings.Length > 0)
            {
                _centerlineWarnings.Append(",");
            }
            _centerlineWarnings.Append("\"");
            _centerlineWarnings.Append(JsonEscape(message));
            _centerlineWarnings.Append("\"");
        }

        private string CenterlineDiagnosticsJson()
        {
            return "{\"warnings\":[" + _centerlineWarnings + "]}";
        }

        private string AutoDetectDiagnosticsJson()
        {
            return "{\"visitedFeatures\":" + _autoDetectVisitedFeatures +
                   ",\"candidateFeatures\":" + _autoDetectCandidateFeatures +
                   ",\"exportedFeatures\":" + _autoDetectExportedFeatures +
                   ",\"skippedFeatures\":" + _autoDetectSkippedFeatures + "}";
        }

        private static object[] ToObjectArray(object value)
        {
            if (value == null)
            {
                return Array.Empty<object>();
            }
            if (value is object[] objects)
            {
                return objects;
            }
            if (value is Array array)
            {
                var result = new object[array.Length];
                for (int i = 0; i < array.Length; i++)
                {
                    result[i] = array.GetValue(i);
                }
                return result;
            }
            return Array.Empty<object>();
        }

        private static int CountJsonObjects(string json)
        {
            int count = 0;
            foreach (char ch in json)
            {
                if (ch == '{')
                {
                    count++;
                }
            }
            return Math.Max(count, 1);
        }

        private static bool SketchPointsClose(dynamic a, dynamic b)
        {
            return PointsCloseMeters((double)a.X, (double)a.Y, (double)a.Z, (double)b.X, (double)b.Y, (double)b.Z);
        }

        private static bool PointsCloseMeters(double ax, double ay, double az, double bx, double by, double bz)
        {
            double dx = ax - bx;
            double dy = ay - by;
            double dz = az - bz;
            return Math.Sqrt(dx * dx + dy * dy + dz * dz) <= 1.0e-9;
        }

        private static double[] UnitVector(double x, double y, double z)
        {
            double length = Math.Sqrt(x * x + y * y + z * z);
            return length < 1.0e-12 ? null : new[] { x / length, y / length, z / length };
        }

        private static double[] PerpendicularVector(double[] startVec, double[] normalVec)
        {
            if (startVec == null || normalVec == null)
            {
                return null;
            }
            return UnitVector(
                normalVec[1] * startVec[2] - normalVec[2] * startVec[1],
                normalVec[2] * startVec[0] - normalVec[0] * startVec[2],
                normalVec[0] * startVec[1] - normalVec[1] * startVec[0]);
        }

        private static bool IsJsonNumberLiteral(string value)
        {
            if (string.IsNullOrEmpty(value))
            {
                return false;
            }
            bool hasDigit = false;
            foreach (char ch in value)
            {
                if (ch >= '0' && ch <= '9')
                {
                    hasDigit = true;
                }
                else if ("+-.eE".IndexOf(ch) < 0)
                {
                    return false;
                }
            }
            return hasDigit;
        }

        private static bool StringEquals(string a, string b)
        {
            return string.Equals(a, b, StringComparison.OrdinalIgnoreCase);
        }

        private static string JsonBool(bool value)
        {
            return value ? "true" : "false";
        }

        private static string JsonEscape(string s)
        {
            return (s ?? "")
                .Replace("\\", "\\\\")
                .Replace("\"", "\\\"")
                .Replace("\r", "\\r")
                .Replace("\n", "\\n");
        }

        private static string ReplaceOrdinalIgnoreCase(string value, string oldValue, string newValue)
        {
            if (string.IsNullOrEmpty(value) || string.IsNullOrEmpty(oldValue))
            {
                return value;
            }

            var output = new StringBuilder();
            int start = 0;
            int index;
            while ((index = value.IndexOf(oldValue, start, StringComparison.OrdinalIgnoreCase)) >= 0)
            {
                output.Append(value, start, index - start);
                output.Append(newValue);
                start = index + oldValue.Length;
            }
            output.Append(value, start, value.Length - start);
            return output.ToString();
        }

        private static double ToDouble(object value)
        {
            return Convert.ToDouble(value, CultureInfo.InvariantCulture);
        }

        private static double Mm(double meters)
        {
            return meters * 1000.0;
        }

        private static string Fmt(double value)
        {
            return value.ToString("0.############", CultureInfo.InvariantCulture);
        }

        private static string JoinDoubles(System.Collections.Generic.IEnumerable<double> values)
        {
            var json = new StringBuilder();
            foreach (double value in values)
            {
                if (json.Length > 0)
                {
                    json.Append(",");
                }
                json.Append(Fmt(value));
            }
            return json.ToString();
        }

        private static void TryWritePayloadExportError(string outputFolder, Exception ex)
        {
            try
            {
                if (string.IsNullOrWhiteSpace(outputFolder))
                {
                    return;
                }

                Directory.CreateDirectory(outputFolder);
                File.WriteAllText(
                    Path.Combine(outputFolder, "payload_export_error.log"),
                    ex.ToString(),
                    Encoding.UTF8);
            }
            catch
            {
                // Best-effort diagnostics only.
            }
        }
    }
}
