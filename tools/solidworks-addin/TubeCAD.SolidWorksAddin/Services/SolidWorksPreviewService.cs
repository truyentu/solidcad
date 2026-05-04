using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.InteropServices;
using SolidWorks.Interop.sldworks;
using SolidWorks.Interop.swconst;
using TubeCAD.SolidWorksAddin.Models;

namespace TubeCAD.SolidWorksAddin.Services
{
    public class SolidWorksPreviewService
    {
        private readonly SldWorks _solidWorksApp;
        private readonly Action<string> _log;

        public SolidWorksPreviewService(SldWorks solidWorksApp, Action<string> log)
        {
            _solidWorksApp = solidWorksApp;
            _log = log ?? (_ => { });
        }

        public PostExportPreviewResult OpenStepAsNewPart(string stepPath)
        {
            var result = new PostExportPreviewResult
            {
                Action = "openStepAsNewPart",
                DocumentPath = stepPath ?? ""
            };

            try
            {
                if (_solidWorksApp == null)
                {
                    result.ErrorMessage = "SolidWorks application is not connected.";
                    return result;
                }

                if (string.IsNullOrWhiteSpace(stepPath) || !File.Exists(stepPath))
                {
                    result.ErrorMessage = "STEP file not found: " + (stepPath ?? "");
                    return result;
                }

                string normalizedStepPath = Path.GetFullPath(stepPath);
                int errors = 0;
                int warnings = 0;
                _log("OpenStepAsNewPart path=" + normalizedStepPath);

                string templatePath = _solidWorksApp.GetUserPreferenceStringValue(
                    (int)swUserPreferenceStringValue_e.swDefaultTemplatePart);
                if (string.IsNullOrWhiteSpace(templatePath) || !File.Exists(templatePath))
                {
                    templatePath = _solidWorksApp.GetDocumentTemplate(
                        (int)swDocumentTypes_e.swDocPART,
                        "",
                        0,
                        0,
                        0);
                }

                if (string.IsNullOrWhiteSpace(templatePath) || !File.Exists(templatePath))
                {
                    result.ErrorMessage = "SolidWorks part template not found.";
                    _log(result.ErrorMessage);
                    return result;
                }

                ModelDoc2 newPart = _solidWorksApp.NewDocument(templatePath, 0, 0, 0) as ModelDoc2;
                if (newPart == null)
                {
                    result.ErrorMessage = "SolidWorks failed to create a new part document from template: " + templatePath;
                    _log(result.ErrorMessage);
                    return result;
                }

                string newPartTitle = newPart.GetTitle();
                _solidWorksApp.ActivateDoc3(newPartTitle, false, (int)swRebuildOnActivation_e.swUserDecision, ref errors);
                _log("OpenStepAsNewPart newPartTitle=" + newPartTitle + " template=" + templatePath + " activateErrors=" + errors);

                ImportStepData importData = _solidWorksApp.GetImportFileData(normalizedStepPath) as ImportStepData;
                if (importData != null)
                {
                    importData.MapConfigurationData = true;
                }

                // Official SOLIDWORKS API guidance uses LoadFile4 for importing non-native files
                // such as STEP. The "i" option imports into the active new part document.
                ModelDoc2 model = _solidWorksApp.LoadFile4(normalizedStepPath, "i", importData, ref errors) as ModelDoc2;

                result.SolidWorksErrors = errors;
                result.SolidWorksWarnings = warnings;

                ModelDoc2 activeModel = _solidWorksApp.ActiveDoc as ModelDoc2;
                if (model == null && activeModel != null && activeModel.GetTitle() == newPartTitle && errors == 0)
                {
                    model = activeModel;
                }

                if (model == null)
                {
                    result.ErrorMessage = "SolidWorks failed to open STEP. errors=" + errors + ", warnings=" + warnings;
                    _log(result.ErrorMessage);
                    return result;
                }

                if ((errors & (int)swFileLoadError_e.swFileRequiresRepairError) != 0 && model is PartDoc part)
                {
                    int repairErrors = part.ImportDiagnosis(true, false, true, 0);
                    _log("OpenStepAsNewPart ImportDiagnosis repairErrors=" + repairErrors);
                }

                result.Success = true;
                result.DocumentTitle = model.GetTitle();
                _solidWorksApp.ActivateDoc3(result.DocumentTitle, false, (int)swRebuildOnActivation_e.swUserDecision, ref errors);
                result.SolidWorksErrors = errors;
                _log("OpenStepAsNewPart success title=" + result.DocumentTitle + " activateErrors=" + errors);
                return result;
            }
            catch (Exception ex)
            {
                result.ErrorMessage = ex.GetType().Name + ": " + ex.Message;
                _log("OpenStepAsNewPart exception=" + result.ErrorMessage);
                return result;
            }
        }

        public PostExportPreviewResult ImportStepIntoCurrentPart(string stepPath)
        {
            var result = new PostExportPreviewResult
            {
                Action = "importStepIntoCurrentPart",
                DocumentPath = stepPath ?? ""
            };

            try
            {
                if (_solidWorksApp == null)
                {
                    result.ErrorMessage = "SolidWorks application is not connected.";
                    return result;
                }

                ModelDoc2 sourceDoc = _solidWorksApp.ActiveDoc as ModelDoc2;
                PartDoc sourcePart = sourceDoc as PartDoc;
                if (sourceDoc == null || sourcePart == null)
                {
                    result.ErrorMessage = "The active SolidWorks document is not a part.";
                    return result;
                }

                if (string.IsNullOrWhiteSpace(stepPath) || !File.Exists(stepPath))
                {
                    result.ErrorMessage = "STEP file not found: " + (stepPath ?? "");
                    return result;
                }

                string normalizedStepPath = Path.GetFullPath(stepPath);
                string sourceTitle = sourceDoc.GetTitle();
                int activateErrors = 0;
                _solidWorksApp.ActivateDoc3(sourceTitle, false, (int)swRebuildOnActivation_e.swUserDecision, ref activateErrors);

                BodySnapshot beforeBodies = SnapshotBodies(sourcePart);
                int solidBefore = beforeBodies.SolidCount;
                int sheetBefore = beforeBodies.SheetCount;
                string timestamp = DateTime.Now.ToString("yyyyMMdd_HHmmss");
                string featureName = "TubeCAD_StraightPreview_Import_" + timestamp;
                int importErrors = 0;

                _log("ImportStepIntoCurrentPart InsertImportedFeature path=" + normalizedStepPath
                    + " source=" + sourceTitle
                    + " solidBefore=" + solidBefore
                    + " sheetBefore=" + sheetBefore
                    + " sourceBox=" + FormatBox(beforeBodies.Bounds));

                object featureObj = sourcePart.InsertImportedFeature(normalizedStepPath, out importErrors);
                Feature feature = featureObj as Feature;
                result.SolidWorksErrors = importErrors;

                if (feature == null || importErrors != 0)
                {
                    result.ErrorMessage = "InsertImportedFeature failed. errors=" + importErrors;
                    _log(result.ErrorMessage);
                    return result;
                }

                feature.Name = featureName;
                sourceDoc.ForceRebuild3(false);

                BodySnapshot afterBodies = SnapshotBodies(sourcePart);
                List<Body2> addedBodies = FindAddedBodies(beforeBodies, afterBodies);
                List<Body2> previewBodies = PreferSheetBodies(addedBodies);
                int solidAfter = afterBodies.SolidCount;
                int sheetAfter = afterBodies.SheetCount;
                string offsetNote = OffsetPreviewBodies(sourceDoc, previewBodies, beforeBodies.Bounds, timestamp);

                result.Success = true;
                result.DocumentTitle = sourceTitle;
                result.ErrorMessage = "Imported preview feature " + featureName
                    + ". solids " + solidBefore + "->" + solidAfter
                    + ", sheets " + sheetBefore + "->" + sheetAfter
                    + ". " + offsetNote;

                _log("ImportStepIntoCurrentPart success feature=" + featureName
                    + " solidAfter=" + solidAfter
                    + " sheetAfter=" + sheetAfter
                    + " addedBodies=" + addedBodies.Count
                    + " previewBodies=" + previewBodies.Count);
                return result;
            }
            catch (Exception ex)
            {
                result.ErrorMessage = ex.GetType().Name + ": " + ex.Message;
                _log("ImportStepIntoCurrentPart exception=" + result.ErrorMessage);
                return result;
            }
        }

        public PostExportPreviewResult ImportStepIntoPreviewConfiguration(string stepPath, string configurationName)
        {
            return new PostExportPreviewResult
            {
                Success = false,
                Action = "importStepIntoPreviewConfiguration",
                ErrorMessage = "ImportStepIntoPreviewConfiguration is not implemented yet.",
                DocumentPath = stepPath ?? ""
            };
        }

        private static int CountBodies(ModelDoc2 model, int bodyType)
        {
            PartDoc part = model as PartDoc;
            if (part == null)
            {
                return 0;
            }

            object bodiesObj = part.GetBodies2(bodyType, false);
            if (bodiesObj is object[] bodies)
            {
                return bodies.Length;
            }

            return 0;
        }

        private string OffsetPreviewBodies(ModelDoc2 model, List<Body2> previewBodies, BoundingBox sourceBox, string timestamp)
        {
            if (previewBodies == null || previewBodies.Count == 0)
            {
                _log("ImportStepIntoCurrentPart offset skipped: no newly added preview bodies found.");
                return "Offset skipped: no new preview bodies found.";
            }

            BoundingBox previewBox = CombineBodyBounds(previewBodies);
            double margin = Math.Max(0.25, LargestSpan(sourceBox) * 0.25);
            double dx = 0.0;
            double dy = sourceBox.Valid && previewBox.Valid
                ? sourceBox.MaxY - previewBox.MinY + margin
                : margin;
            double dz = 0.0;

            _log("ImportStepIntoCurrentPart offset input previewBox=" + FormatBox(previewBox)
                + " sourceBox=" + FormatBox(sourceBox)
                + " marginM=" + FormatDouble(margin)
                + " offsetM=(" + FormatDouble(dx) + "," + FormatDouble(dy) + "," + FormatDouble(dz) + ")");

            try
            {
                for (int i = 0; i < previewBodies.Count; i++)
                {
                    TryNameBody(previewBodies[i], "TubeCAD_StraightPreview_Body_" + timestamp + "_" + (i + 1));
                }

                model.ClearSelection2(true);
                SelectionMgr selectionMgr = model.SelectionManager as SelectionMgr;
                SelectData selectData = selectionMgr?.CreateSelectData();
                if (selectData == null)
                {
                    _log("ImportStepIntoCurrentPart offset failed: CreateSelectData returned null.");
                    return "Offset failed: could not create SolidWorks selection data.";
                }

                selectData.Mark = 1;
                bool selectedAny = false;
                for (int i = 0; i < previewBodies.Count; i++)
                {
                    bool selected = previewBodies[i].Select2(selectedAny, selectData);
                    _log("ImportStepIntoCurrentPart select previewBody index=" + i
                        + " name=" + SafeBodyName(previewBodies[i])
                        + " type=" + SafeBodyType(previewBodies[i])
                        + " selected=" + selected);
                    selectedAny = selectedAny || selected;
                }

                if (!selectedAny)
                {
                    model.ClearSelection2(true);
                    return "Offset failed: could not select imported preview body.";
                }

                Feature moveFeature = model.FeatureManager.InsertMoveCopyBody2(
                    dx, dy, dz,
                    0.0,
                    0.0, 0.0, 0.0,
                    0.0, 0.0, 0.0,
                    false,
                    1) as Feature;

                model.ClearSelection2(true);

                if (moveFeature == null)
                {
                    _log("ImportStepIntoCurrentPart offset failed: InsertMoveCopyBody2 returned null.");
                    return "Offset failed: Move/Copy Body returned null.";
                }

                string moveFeatureName = "TubeCAD_StraightPreview_Offset_" + timestamp;
                moveFeature.Name = moveFeatureName;
                model.ForceRebuild3(false);
                model.ViewZoomtofit2();

                _log("ImportStepIntoCurrentPart offset success feature=" + moveFeatureName
                    + " offsetM=(" + FormatDouble(dx) + "," + FormatDouble(dy) + "," + FormatDouble(dz) + ")");
                return "Offset preview by " + FormatDouble(dy * 1000.0) + " mm on +Y.";
            }
            catch (Exception ex)
            {
                string message = ex.GetType().Name + ": " + ex.Message;
                _log("ImportStepIntoCurrentPart offset exception=" + message);
                return "Offset failed: " + message;
            }
        }

        private static BodySnapshot SnapshotBodies(PartDoc part)
        {
            var snapshot = new BodySnapshot();
            snapshot.AllBodies = GetBodies(part, (int)swBodyType_e.swAllBodies);
            snapshot.SolidCount = GetBodies(part, (int)swBodyType_e.swSolidBody).Count;
            snapshot.SheetCount = GetBodies(part, (int)swBodyType_e.swSheetBody).Count;
            snapshot.Bounds = CombineBodyBounds(snapshot.AllBodies);

            foreach (Body2 body in snapshot.AllBodies)
            {
                IntPtr key = GetComIdentity(body);
                if (key != IntPtr.Zero)
                {
                    snapshot.Keys.Add(key);
                }
            }

            return snapshot;
        }

        private static List<Body2> GetBodies(PartDoc part, int bodyType)
        {
            var bodies = new List<Body2>();
            if (part == null)
            {
                return bodies;
            }

            object bodiesObj = part.GetBodies2(bodyType, false);
            if (bodiesObj is object[] bodyArray)
            {
                foreach (object bodyObj in bodyArray)
                {
                    if (bodyObj is Body2 body)
                    {
                        bodies.Add(body);
                    }
                }
            }

            return bodies;
        }

        private static List<Body2> FindAddedBodies(BodySnapshot beforeBodies, BodySnapshot afterBodies)
        {
            var added = new List<Body2>();
            foreach (Body2 body in afterBodies.AllBodies)
            {
                IntPtr key = GetComIdentity(body);
                if (key == IntPtr.Zero || !beforeBodies.Keys.Contains(key))
                {
                    added.Add(body);
                }
            }

            return added;
        }

        private static List<Body2> PreferSheetBodies(List<Body2> bodies)
        {
            var sheets = new List<Body2>();
            foreach (Body2 body in bodies)
            {
                if (SafeBodyType(body) == (int)swBodyType_e.swSheetBody)
                {
                    sheets.Add(body);
                }
            }

            return sheets.Count > 0 ? sheets : bodies;
        }

        private static IntPtr GetComIdentity(object comObject)
        {
            if (comObject == null)
            {
                return IntPtr.Zero;
            }

            IntPtr pointer = IntPtr.Zero;
            try
            {
                pointer = Marshal.GetIUnknownForObject(comObject);
                return pointer;
            }
            catch
            {
                return IntPtr.Zero;
            }
            finally
            {
                if (pointer != IntPtr.Zero)
                {
                    Marshal.Release(pointer);
                }
            }
        }

        private static BoundingBox CombineBodyBounds(List<Body2> bodies)
        {
            var combined = new BoundingBox();
            foreach (Body2 body in bodies)
            {
                BoundingBox box = GetBodyBounds(body);
                if (box.Valid)
                {
                    combined.Include(box);
                }
            }

            return combined;
        }

        private static BoundingBox GetBodyBounds(Body2 body)
        {
            var box = new BoundingBox();
            try
            {
                object raw = body.GetBodyBox();
                if (raw is double[] values && values.Length >= 6)
                {
                    box.Include(values[0], values[1], values[2]);
                    box.Include(values[3], values[4], values[5]);
                }
            }
            catch
            {
                // Bounding boxes are diagnostics/layout aids only; ignore failed bodies.
            }

            return box;
        }

        private static double LargestSpan(BoundingBox box)
        {
            if (!box.Valid)
            {
                return 0.25;
            }

            return Math.Max(box.MaxX - box.MinX, Math.Max(box.MaxY - box.MinY, box.MaxZ - box.MinZ));
        }

        private static string FormatBox(BoundingBox box)
        {
            if (!box.Valid)
            {
                return "invalid";
            }

            return "["
                + FormatDouble(box.MinX) + "," + FormatDouble(box.MinY) + "," + FormatDouble(box.MinZ)
                + " -> "
                + FormatDouble(box.MaxX) + "," + FormatDouble(box.MaxY) + "," + FormatDouble(box.MaxZ)
                + "]";
        }

        private static string FormatDouble(double value)
        {
            return value.ToString("0.######", System.Globalization.CultureInfo.InvariantCulture);
        }

        private static void TryNameBody(Body2 body, string name)
        {
            try
            {
                body.Name = name;
            }
            catch
            {
                // Body naming can fail for some imported bodies; feature naming still provides traceability.
            }
        }

        private static string SafeBodyName(Body2 body)
        {
            try
            {
                return body.Name ?? "";
            }
            catch
            {
                return "";
            }
        }

        private static int SafeBodyType(Body2 body)
        {
            try
            {
                return body.GetType();
            }
            catch
            {
                return int.MinValue;
            }
        }

        private class BodySnapshot
        {
            public List<Body2> AllBodies { get; set; } = new List<Body2>();
            public HashSet<IntPtr> Keys { get; } = new HashSet<IntPtr>();
            public int SolidCount { get; set; }
            public int SheetCount { get; set; }
            public BoundingBox Bounds { get; set; } = new BoundingBox();
        }

        private class BoundingBox
        {
            public bool Valid { get; private set; }
            public double MinX { get; private set; }
            public double MinY { get; private set; }
            public double MinZ { get; private set; }
            public double MaxX { get; private set; }
            public double MaxY { get; private set; }
            public double MaxZ { get; private set; }

            public void Include(BoundingBox box)
            {
                if (!box.Valid)
                {
                    return;
                }

                Include(box.MinX, box.MinY, box.MinZ);
                Include(box.MaxX, box.MaxY, box.MaxZ);
            }

            public void Include(double x, double y, double z)
            {
                if (!Valid)
                {
                    MinX = MaxX = x;
                    MinY = MaxY = y;
                    MinZ = MaxZ = z;
                    Valid = true;
                    return;
                }

                MinX = Math.Min(MinX, x);
                MinY = Math.Min(MinY, y);
                MinZ = Math.Min(MinZ, z);
                MaxX = Math.Max(MaxX, x);
                MaxY = Math.Max(MaxY, y);
                MaxZ = Math.Max(MaxZ, z);
            }
        }
    }
}
