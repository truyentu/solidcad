Attribute VB_Name = "TubeCADExportPayload"
Option Explicit

Private Const swDocPART As Long = 1
Private Const swSaveAsCurrentVersion As Long = 0
Private Const swSaveAsOptions_Silent As Long = 1
Private Const swSketchUNKNOWN As Long = -1
Private Const swSketchLINE As Long = 0
Private Const swSketchARC As Long = 1
Private Const swSketchSPLINE As Long = 3

Private mAutoDetectVisitedFeatures As Long
Private mAutoDetectCandidateFeatures As Long
Private mAutoDetectExportedFeatures As Long
Private mAutoDetectSkippedFeatures As Long
Private mAutoDetectFeatureScanJson As String
Private mCenterlineWarningsJson As String

Sub main()
    On Error GoTo FatalError

    Dim swApp As Object
    Set swApp = Application.SldWorks

    Dim model As Object
    Set model = swApp.ActiveDoc
    If model Is Nothing Then
        MsgBox "Open a SolidWorks part before running TubeCAD export.", vbCritical
        Exit Sub
    End If

    If model.GetType <> swDocPART Then
        MsgBox "TubeCAD payload MVP supports active Part documents only.", vbCritical
        Exit Sub
    End If

    Dim folder As String
    folder = BrowseForFolder("Select TubeCAD payload output folder")
    If Len(folder) = 0 Then Exit Sub

    Dim stepPath As String
    stepPath = folder & "\tube_trimmed.step"

    Dim errors As Long
    Dim warnings As Long
    Dim ok As Boolean
    ok = model.Extension.SaveAs(stepPath, swSaveAsCurrentVersion, swSaveAsOptions_Silent, Nothing, errors, warnings)
    If Not ok Then
        MsgBox "Failed to export STEP. SolidWorks error code: " & CStr(errors), vbCritical
        Exit Sub
    End If

    Dim metadataPath As String
    metadataPath = folder & "\tube_metadata.json"
    WriteMetadata model, metadataPath

    MsgBox "TubeCAD payload exported:" & vbCrLf & stepPath & vbCrLf & metadataPath, vbInformation
    Exit Sub

FatalError:
    MsgBox "TubeCAD payload export stopped:" & vbCrLf & Err.Description, vbCritical
End Sub

Private Sub WriteMetadata(ByVal model As Object, ByVal metadataPath As String)
    mAutoDetectVisitedFeatures = 0
    mAutoDetectCandidateFeatures = 0
    mAutoDetectExportedFeatures = 0
    mAutoDetectSkippedFeatures = 0
    mAutoDetectFeatureScanJson = ""
    mCenterlineWarningsJson = ""

    Dim od As String
    Dim wt As String
    od = ReadNumericCustomPropertyJson(model, "OuterDiameterMm")
    wt = ReadNumericCustomPropertyJson(model, "WallThicknessMm")

    Dim json As String
    json = "{" & vbCrLf
    json = json & "  ""schemaVersion"": 1," & vbCrLf
    json = json & "  ""source"": {""system"": ""SolidWorks"", ""version"": ""2025"", ""documentPath"": """ & JsonEscape(model.GetPathName) & """, ""bodyName"": ""ActivePart""}," & vbCrLf
    json = json & "  ""units"": ""mm""," & vbCrLf
    json = json & "  ""stepFile"": ""tube_trimmed.step""," & vbCrLf
    json = json & "  ""tube"": {""id"": 1, ""name"": """ & JsonEscape(model.GetTitle) & """, ""outerDiameterMm"": " & od & ", ""wallThicknessMm"": " & wt & "}," & vbCrLf
    json = json & "  ""centerline"": [" & vbCrLf
    json = json & ReadTubeCenterlineJson(model)
    json = json & "  ]," & vbCrLf
    json = json & "  ""centerlineDiagnostics"": " & CenterlineDiagnosticsJson() & "," & vbCrLf
    json = json & "  ""notches"": [" & vbCrLf
    json = json & ReadTubeNotchesJson(model)
    json = json & "  ]," & vbCrLf
    json = json & "  ""autoDetectDiagnostics"": " & AutoDetectDiagnosticsJson() & "," & vbCrLf
    json = json & "  ""autoDetectFeatureScan"": [" & vbCrLf
    json = json & mAutoDetectFeatureScanJson
    If Len(mAutoDetectFeatureScanJson) > 0 Then json = json & vbCrLf
    json = json & "  ]" & vbCrLf
    json = json & "}" & vbCrLf

    Dim f As Integer
    f = FreeFile
    Open metadataPath For Output As #f
    Print #f, json
    Close #f
End Sub

Private Function ReadCustomProperty(ByVal model As Object, ByVal name As String) As String
    Dim mgr As Object
    Set mgr = model.Extension.CustomPropertyManager("")

    Dim valueOut As String
    Dim resolvedValue As String
    Dim wasResolved As Boolean
    Dim linkedToProperty As Boolean
    mgr.Get6 name, False, valueOut, resolvedValue, wasResolved, linkedToProperty

    ReadCustomProperty = resolvedValue
    If Len(ReadCustomProperty) = 0 Then ReadCustomProperty = valueOut
End Function

Private Function ReadNumericCustomPropertyJson(ByVal model As Object, ByVal name As String) As String
    Dim raw As String
    raw = Trim$(ReadCustomProperty(model, name))
    raw = Replace(raw, "mm", "", 1, -1, vbTextCompare)
    raw = Replace(raw, " ", "")
    raw = Replace(raw, ",", ".")

    If Not IsJsonNumberLiteral(raw) Then
        Err.Raise vbObjectError + 100, , "Custom property " & name & " must be a numeric millimeter value."
    End If

    ReadNumericCustomPropertyJson = raw
End Function

Private Function AutoDetectDiagnosticsJson() As String
    AutoDetectDiagnosticsJson = "{""visitedFeatures"":" & CStr(mAutoDetectVisitedFeatures) & _
        ",""candidateFeatures"":" & CStr(mAutoDetectCandidateFeatures) & _
        ",""exportedFeatures"":" & CStr(mAutoDetectExportedFeatures) & _
        ",""skippedFeatures"":" & CStr(mAutoDetectSkippedFeatures) & "}"
End Function

Private Function CenterlineDiagnosticsJson() As String
    CenterlineDiagnosticsJson = "{""warnings"":[" & mCenterlineWarningsJson & "]}"
End Function

Private Sub AppendCenterlineWarning(ByVal message As String)
    If Len(mCenterlineWarningsJson) > 0 Then mCenterlineWarningsJson = mCenterlineWarningsJson & ","
    mCenterlineWarningsJson = mCenterlineWarningsJson & """" & JsonEscape(message) & """"
End Sub

Private Function JsonBool(ByVal value As Boolean) As String
    If value Then
        JsonBool = "true"
    Else
        JsonBool = "false"
    End If
End Function

Private Function IsJsonNumberLiteral(ByVal value As String) As Boolean
    Dim i As Long
    Dim ch As String
    Dim hasDigit As Boolean

    If Len(value) = 0 Then Exit Function

    For i = 1 To Len(value)
        ch = Mid$(value, i, 1)
        If ch >= "0" And ch <= "9" Then
            hasDigit = True
        ElseIf InStr(1, "+-.eE", ch, vbBinaryCompare) = 0 Then
            Exit Function
        End If
    Next i

    IsJsonNumberLiteral = hasDigit
End Function

Private Function JsonEscape(ByVal s As String) As String
    s = Replace(s, "\", "\\")
    s = Replace(s, Chr$(34), "\" & Chr$(34))
    JsonEscape = s
End Function

Private Function Mm(ByVal meters As Double) As Double
    Mm = meters * 1000#
End Function

Private Function PointJson(ByVal p As Variant) As String
    PointJson = "[" & FormatNumberInvariant(Mm(CDbl(p(0)))) & "," & _
                      FormatNumberInvariant(Mm(CDbl(p(1)))) & "," & _
                      FormatNumberInvariant(Mm(CDbl(p(2)))) & "]"
End Function

Private Function FormatNumberInvariant(ByVal value As Double) As String
    FormatNumberInvariant = Replace(Format$(value, "0.############"), ",", ".")
End Function

Private Function ReadTubeCenterlineJson(ByVal model As Object) As String
    Dim feat As Object
    Set feat = model.FirstFeature
    Do While Not feat Is Nothing
        If StrComp(feat.Name, "TubeCenterline", vbTextCompare) = 0 Then
            ReadTubeCenterlineJson = ReadSketchSegmentsJson(feat)
            Exit Function
        End If
        Set feat = feat.GetNextFeature
    Loop

    Err.Raise vbObjectError + 102, , "Required 3D sketch named TubeCenterline was not found."
End Function

Private Function ReadTubeNotchesJson(ByVal model As Object) As String
    Dim json As String
    Dim feat As Object
    Dim autoIndex As Long
    Set feat = model.FirstFeature

    Do While Not feat Is Nothing
        mAutoDetectVisitedFeatures = mAutoDetectVisitedFeatures + 1
        AppendAutoDetectFeatureScan feat, mAutoDetectVisitedFeatures

        If IsAutoNotchCandidate(feat) Then
            mAutoDetectCandidateFeatures = mAutoDetectCandidateFeatures + 1

            Dim notchId As String
            notchId = ExportNotchId(feat, autoIndex + 1)

            Dim featureJson As String
            featureJson = NotchFeatureJson(feat, notchId, Not IsTubeNotchFeature(feat))
            If Len(featureJson) > 0 Then
                If Len(json) > 0 Then json = json & "," & vbCrLf
                json = json & featureJson
                mAutoDetectExportedFeatures = mAutoDetectExportedFeatures + 1
                If Not IsTubeNotchFeature(feat) Then autoIndex = autoIndex + 1
            Else
                mAutoDetectSkippedFeatures = mAutoDetectSkippedFeatures + 1
            End If
        End If

        Set feat = feat.GetNextFeature
    Loop

    If Len(json) > 0 Then json = json & vbCrLf
    ReadTubeNotchesJson = json
End Function

Private Function IsTubeNotchFeature(ByVal feat As Object) As Boolean
    IsTubeNotchFeature = (StrComp(Left$(feat.Name, Len("TubeNotch_")), "TubeNotch_", vbTextCompare) = 0)
End Function

Private Function SafeFeatureTypeName(ByVal feat As Object) As String
    On Error GoTo TypeError
    SafeFeatureTypeName = feat.GetTypeName2
    Exit Function
TypeError:
    Err.Clear
    SafeFeatureTypeName = ""
End Function

Private Function IsExcludedFeatureType(ByVal typeName As String) As Boolean
    IsExcludedFeatureType = _
        (StrComp(typeName, "ProfileFeature", vbTextCompare) = 0 Or _
         StrComp(typeName, "3DProfileFeature", vbTextCompare) = 0 Or _
         StrComp(typeName, "RefPlane", vbTextCompare) = 0 Or _
         StrComp(typeName, "RefAxis", vbTextCompare) = 0 Or _
         StrComp(typeName, "OriginProfileFeature", vbTextCompare) = 0 Or _
         StrComp(typeName, "HistoryFolder", vbTextCompare) = 0 Or _
         StrComp(typeName, "CommentsFolder", vbTextCompare) = 0 Or _
         StrComp(typeName, "SolidBodyFolder", vbTextCompare) = 0)
End Function

Private Function IsCutLikeFeature(ByVal feat As Object, ByVal typeName As String) As Boolean
    If IsTubeNotchFeature(feat) Then
        IsCutLikeFeature = True
        Exit Function
    End If

    If InStr(1, typeName, "Cut", vbTextCompare) > 0 Then
        IsCutLikeFeature = True
        Exit Function
    End If

    If StrComp(typeName, "ICE", vbTextCompare) = 0 Then
        IsCutLikeFeature = True
        Exit Function
    End If

    If InStr(1, feat.Name, "cut", vbTextCompare) > 0 Then
        IsCutLikeFeature = True
        Exit Function
    End If

    If InStr(1, feat.Name, "notch", vbTextCompare) > 0 Then
        IsCutLikeFeature = True
        Exit Function
    End If
End Function

Private Sub AppendAutoDetectFeatureScan(ByVal feat As Object, ByVal featureIndex As Long)
    On Error GoTo ScanError

    Dim typeName As String
    typeName = SafeFeatureTypeName(feat)

    Dim excluded As Boolean
    Dim cutLike As Boolean
    Dim loopCount As Long
    Dim candidate As Boolean

    excluded = IsExcludedFeatureType(typeName)
    cutLike = IsCutLikeFeature(feat, typeName)
    loopCount = CountValidBoundaryLoops(feat)
    candidate = (Not excluded And cutLike And loopCount > 0 And (IsTubeNotchFeature(feat) Or loopCount <= 12))

    If Len(mAutoDetectFeatureScanJson) > 0 Then mAutoDetectFeatureScanJson = mAutoDetectFeatureScanJson & "," & vbCrLf
    mAutoDetectFeatureScanJson = mAutoDetectFeatureScanJson & _
        "    {""index"":" & CStr(featureIndex) & _
        ",""name"":""" & JsonEscape(feat.Name) & """" & _
        ",""typeName"":""" & JsonEscape(typeName) & """" & _
        ",""excluded"":" & JsonBool(excluded) & _
        ",""cutLike"":" & JsonBool(cutLike) & _
        ",""loopCount"":" & CStr(loopCount) & _
        ",""candidate"":" & JsonBool(candidate) & "}"
    Exit Sub

ScanError:
    Err.Clear
    If Len(mAutoDetectFeatureScanJson) > 0 Then mAutoDetectFeatureScanJson = mAutoDetectFeatureScanJson & "," & vbCrLf
    mAutoDetectFeatureScanJson = mAutoDetectFeatureScanJson & _
        "    {""index"":" & CStr(featureIndex) & _
        ",""name"":""<scan-error>"",""typeName"":"""",""excluded"":false,""cutLike"":false,""loopCount"":0,""candidate"":false}"
End Sub

Private Function CountValidBoundaryLoops(ByVal notchFeature As Object) As Long
    On Error GoTo CountError

    Dim faces As Variant
    faces = notchFeature.GetFaces
    If Not VariantHasArrayItems(faces) Then Exit Function

    Dim faceIndex As Long
    For faceIndex = LBound(faces) To UBound(faces)
        Dim face As Object
        Set face = faces(faceIndex)

        Dim loops As Variant
        loops = face.GetLoops
        If VariantHasArrayItems(loops) Then
            Dim loopIndex As Long
            For loopIndex = LBound(loops) To UBound(loops)
                Dim loopObj As Object
                Set loopObj = loops(loopIndex)
                Dim loopEdges As Variant
                loopEdges = loopObj.GetEdges
                If VariantHasArrayItems(loopEdges) Then
                    CountValidBoundaryLoops = CountValidBoundaryLoops + 1
                End If
            Next loopIndex
        Else
            Dim faceEdges As Variant
            faceEdges = face.GetEdges
            If VariantHasArrayItems(faceEdges) Then
                CountValidBoundaryLoops = CountValidBoundaryLoops + 1
            End If
        End If
    Next faceIndex
    Exit Function

CountError:
    Err.Clear
    CountValidBoundaryLoops = 0
End Function

Private Function IsAutoNotchCandidate(ByVal feat As Object) As Boolean
    Dim typeName As String
    typeName = SafeFeatureTypeName(feat)

    If IsExcludedFeatureType(typeName) Then Exit Function
    If Not IsCutLikeFeature(feat, typeName) Then Exit Function

    Dim loopCount As Long
    loopCount = CountValidBoundaryLoops(feat)
    If loopCount <= 0 Then Exit Function

    If Not IsTubeNotchFeature(feat) And loopCount > 12 Then Exit Function

    IsAutoNotchCandidate = True
End Function

Private Function ExportNotchId(ByVal feat As Object, ByVal autoIndex As Long) As String
    If IsTubeNotchFeature(feat) Then
        ExportNotchId = feat.Name
    Else
        ExportNotchId = "AutoNotch_" & CStr(autoIndex)
    End If
End Function

Private Function NotchFeatureJson(ByVal notchFeature As Object, ByVal notchId As String, ByVal autoDetected As Boolean) As String
    Dim sketchFeature As Object
    Set sketchFeature = FindFirstSketchSubFeature(notchFeature)

    Dim typeName As String
    typeName = SafeFeatureTypeName(notchFeature)

    Dim json As String
    json = "    {" & vbCrLf
    json = json & "      ""id"": """ & JsonEscape(notchId) & """," & vbCrLf
    json = json & "      ""sourceFeature"": """ & JsonEscape(notchId) & """," & vbCrLf
    json = json & "      ""sourceSolidWorksFeature"": """ & JsonEscape(notchFeature.Name) & """," & vbCrLf
    json = json & "      ""sourceFeatureType"": """ & JsonEscape(typeName) & """," & vbCrLf
    json = json & "      ""autoDetected"": " & LCase$(CStr(autoDetected)) & "," & vbCrLf
    If sketchFeature Is Nothing Then
        json = json & "      ""sourceSketch"": null," & vbCrLf
    Else
        json = json & "      ""sourceSketch"": """ & JsonEscape(sketchFeature.Name) & """," & vbCrLf
    End If
    json = json & "      ""extraction"": ""autoFeatureCutBoundary""," & vbCrLf
    json = json & "      ""boundaryLoops"": [" & vbCrLf
    json = json & ReadNotchBoundaryLoopsJson(notchFeature, notchId, "        ")
    json = json & "      ]," & vbCrLf
    json = json & "      ""profileSegments"": ["
    If sketchFeature Is Nothing Then
        json = json & "]" & vbCrLf
    Else
        json = json & vbCrLf
        json = json & ReadSketchSegmentsJsonWithIndent(sketchFeature, "        ", "notch profile sketch")
        json = json & "      ]" & vbCrLf
    End If
    json = json & "    }"
    NotchFeatureJson = json
End Function

Private Function ReadNotchBoundaryLoopsJson(ByVal notchFeature As Object, ByVal exportFeatureName As String, ByVal indent As String) As String
    On Error GoTo BoundaryError

    Dim faces As Variant
    faces = notchFeature.GetFaces
    If Not VariantHasArrayItems(faces) Then
        ReadNotchBoundaryLoopsJson = ""
        Exit Function
    End If

    Dim json As String
    Dim faceIndex As Long
    Dim loopIndex As Long
    Dim loopId As Long
    loopId = 1

    For faceIndex = LBound(faces) To UBound(faces)
        Dim face As Object
        Set face = faces(faceIndex)

        Dim loops As Variant
        loops = face.GetLoops
        If VariantHasArrayItems(loops) Then
            For loopIndex = LBound(loops) To UBound(loops)
                Dim loopObj As Object
                Set loopObj = loops(loopIndex)

                Dim loopEdges As Variant
                loopEdges = loopObj.GetEdges
                If VariantHasArrayItems(loopEdges) Then
                    AppendBoundaryLoopJson json, exportFeatureName, loopId, loopEdges, indent
                    loopId = loopId + 1
                End If
            Next loopIndex
        Else
            Dim faceEdges As Variant
            faceEdges = face.GetEdges
            If VariantHasArrayItems(faceEdges) Then
                AppendBoundaryLoopJson json, exportFeatureName, loopId, faceEdges, indent
                loopId = loopId + 1
            End If
        End If
    Next faceIndex

    If Len(json) > 0 Then json = json & vbCrLf
    ReadNotchBoundaryLoopsJson = json
    Exit Function

BoundaryError:
    Err.Clear
    ReadNotchBoundaryLoopsJson = ""
End Function

Private Sub AppendBoundaryLoopJson(ByRef json As String, ByVal featureName As String, ByVal loopId As Long, ByVal edges As Variant, ByVal indent As String)
    If Len(json) > 0 Then json = json & "," & vbCrLf

    json = json & indent & "{" & vbCrLf
    json = json & indent & "  ""id"": """ & JsonEscape(featureName & "_loop_" & CStr(loopId)) & """," & vbCrLf
    json = json & indent & "  ""extraction"": ""featureFaceLoop""," & vbCrLf
    json = json & indent & "  ""points"": [" & vbCrLf
    json = json & BoundaryEdgesPointsJson(edges, indent & "    ")
    json = json & indent & "  ]" & vbCrLf
    json = json & indent & "}"
End Sub

Private Function BoundaryEdgesPointsJson(ByVal edges As Variant, ByVal indent As String) As String
    Dim json As String
    Dim edgeIndex As Long

    For edgeIndex = LBound(edges) To UBound(edges)
        Dim edge As Object
        Set edge = edges(edgeIndex)

        Dim edgeJson As String
        edgeJson = EdgeSamplePointsJson(edge, indent, Len(json) > 0)
        If Len(edgeJson) > 0 Then json = json & edgeJson
    Next edgeIndex

    BoundaryEdgesPointsJson = json & vbCrLf
End Function

Private Function EdgeSamplePointsJson(ByVal edge As Object, ByVal indent As String, ByVal prefixComma As Boolean) As String
    On Error GoTo VertexFallback

    Dim curve As Object
    Set curve = edge.GetCurve

    Dim params As Variant
    params = edge.GetCurveParams2
    If Not VariantHasArrayItems(params) Or UBound(params) < 7 Then GoTo VertexFallback

    Dim firstParam As Double
    Dim lastParam As Double
    firstParam = CDbl(params(6))
    lastParam = CDbl(params(7))

    Dim sampleCount As Long
    sampleCount = BoundaryEdgeSampleCount(curve, firstParam, lastParam)

    Dim json As String
    Dim i As Long
    For i = 0 To sampleCount
        Dim t As Double
        If sampleCount = 0 Then
            t = firstParam
        Else
            t = firstParam + (lastParam - firstParam) * (CDbl(i) / CDbl(sampleCount))
        End If

        Dim evaluated As Variant
        evaluated = curve.Evaluate2(t, 0)
        If VariantHasArrayItems(evaluated) And UBound(evaluated) >= 2 Then
            If prefixComma Or Len(json) > 0 Then json = json & "," & vbCrLf
            json = json & indent & PointCoordsJson(CDbl(evaluated(0)), CDbl(evaluated(1)), CDbl(evaluated(2)))
        End If
    Next i

    EdgeSamplePointsJson = json
    Exit Function

VertexFallback:
    Err.Clear
    EdgeSamplePointsJson = EdgeVertexPointsJson(edge, indent, prefixComma)
End Function

Private Function BoundaryEdgeSampleCount(ByVal curve As Object, ByVal firstParam As Double, ByVal lastParam As Double) As Long
    On Error GoTo SafeCurvedDefault

    Dim startPoint As Variant
    Dim quarterPoint As Variant
    Dim midPoint As Variant
    Dim threeQuarterPoint As Variant
    Dim endPoint As Variant
    startPoint = curve.Evaluate2(firstParam, 0)
    quarterPoint = curve.Evaluate2(firstParam + (lastParam - firstParam) * 0.25, 0)
    midPoint = curve.Evaluate2(firstParam + (lastParam - firstParam) * 0.5, 0)
    threeQuarterPoint = curve.Evaluate2(firstParam + (lastParam - firstParam) * 0.75, 0)
    endPoint = curve.Evaluate2(lastParam, 0)
    If Not VariantHasArrayItems(startPoint) Or Not VariantHasArrayItems(quarterPoint) Or _
       Not VariantHasArrayItems(midPoint) Or Not VariantHasArrayItems(threeQuarterPoint) Or _
       Not VariantHasArrayItems(endPoint) Then
        GoTo SafeCurvedDefault
    End If
    If UBound(startPoint) < 2 Or UBound(quarterPoint) < 2 Or UBound(midPoint) < 2 Or _
       UBound(threeQuarterPoint) < 2 Or UBound(endPoint) < 2 Then
        GoTo SafeCurvedDefault
    End If

    Dim chordMeters As Double
    chordMeters = PointArrayDistanceMeters(startPoint, endPoint)

    Dim deviationMeters As Double
    deviationMeters = PointToLineDeviationMeters(midPoint, startPoint, endPoint)
    deviationMeters = MaxDouble(deviationMeters, PointToLineDeviationMeters(quarterPoint, startPoint, endPoint))
    deviationMeters = MaxDouble(deviationMeters, PointToLineDeviationMeters(threeQuarterPoint, startPoint, endPoint))

    ' Keep true line/polygon edges light so hex/slot corners stay sharp; sample curved edges densely.
    If deviationMeters <= 0.000025 Then
        BoundaryEdgeSampleCount = 1
        Exit Function
    End If

    If chordMeters <= 0.000001 Then
        BoundaryEdgeSampleCount = 128
    Else
        BoundaryEdgeSampleCount = ClampLong(CeilingLong(Mm(chordMeters) / 0.5), 48, 192)
    End If
    Exit Function

SafeCurvedDefault:
    Err.Clear
    BoundaryEdgeSampleCount = 96
End Function

Private Function PointArrayDistanceMeters(ByVal a As Variant, ByVal b As Variant) As Double
    Dim dx As Double
    Dim dy As Double
    Dim dz As Double
    dx = CDbl(a(0)) - CDbl(b(0))
    dy = CDbl(a(1)) - CDbl(b(1))
    dz = CDbl(a(2)) - CDbl(b(2))
    PointArrayDistanceMeters = Sqr(dx * dx + dy * dy + dz * dz)
End Function

Private Function PointToLineDeviationMeters(ByVal p As Variant, ByVal a As Variant, ByVal b As Variant) As Double
    Dim ax As Double
    Dim ay As Double
    Dim az As Double
    Dim bx As Double
    Dim by As Double
    Dim bz As Double
    Dim px As Double
    Dim py As Double
    Dim pz As Double
    ax = CDbl(a(0)): ay = CDbl(a(1)): az = CDbl(a(2))
    bx = CDbl(b(0)): by = CDbl(b(1)): bz = CDbl(b(2))
    px = CDbl(p(0)): py = CDbl(p(1)): pz = CDbl(p(2))

    Dim vx As Double
    Dim vy As Double
    Dim vz As Double
    vx = bx - ax: vy = by - ay: vz = bz - az

    Dim wx As Double
    Dim wy As Double
    Dim wz As Double
    wx = px - ax: wy = py - ay: wz = pz - az

    Dim vv As Double
    vv = vx * vx + vy * vy + vz * vz
    If vv <= 0.000000000001 Then
        PointToLineDeviationMeters = Sqr(wx * wx + wy * wy + wz * wz)
        Exit Function
    End If

    Dim t As Double
    t = (wx * vx + wy * vy + wz * vz) / vv
    If t < 0# Then t = 0#
    If t > 1# Then t = 1#

    Dim cx As Double
    Dim cy As Double
    Dim cz As Double
    cx = ax + t * vx: cy = ay + t * vy: cz = az + t * vz
    PointToLineDeviationMeters = Sqr((px - cx) * (px - cx) + (py - cy) * (py - cy) + (pz - cz) * (pz - cz))
End Function

Private Function CeilingLong(ByVal value As Double) As Long
    CeilingLong = CLng(Int(value))
    If CDbl(CeilingLong) < value Then CeilingLong = CeilingLong + 1
End Function

Private Function ClampLong(ByVal value As Long, ByVal minValue As Long, ByVal maxValue As Long) As Long
    If value < minValue Then
        ClampLong = minValue
    ElseIf value > maxValue Then
        ClampLong = maxValue
    Else
        ClampLong = value
    End If
End Function

Private Function MaxDouble(ByVal a As Double, ByVal b As Double) As Double
    If a >= b Then
        MaxDouble = a
    Else
        MaxDouble = b
    End If
End Function

Private Function EdgeVertexPointsJson(ByVal edge As Object, ByVal indent As String, ByVal prefixComma As Boolean) As String
    On Error GoTo NoVertices

    Dim json As String
    Dim startVertex As Object
    Dim endVertex As Object
    Set startVertex = edge.GetStartVertex
    Set endVertex = edge.GetEndVertex

    If Not startVertex Is Nothing Then
        Dim sp As Variant
        sp = startVertex.GetPoint
        If VariantHasArrayItems(sp) And UBound(sp) >= 2 Then
            If prefixComma Then json = json & "," & vbCrLf
            json = json & indent & PointCoordsJson(CDbl(sp(0)), CDbl(sp(1)), CDbl(sp(2)))
        End If
    End If

    If Not endVertex Is Nothing Then
        Dim ep As Variant
        ep = endVertex.GetPoint
        If VariantHasArrayItems(ep) And UBound(ep) >= 2 Then
            If prefixComma Or Len(json) > 0 Then json = json & "," & vbCrLf
            json = json & indent & PointCoordsJson(CDbl(ep(0)), CDbl(ep(1)), CDbl(ep(2)))
        End If
    End If

    EdgeVertexPointsJson = json
    Exit Function

NoVertices:
    Err.Clear
    EdgeVertexPointsJson = ""
End Function

Private Function PointCoordsJson(ByVal xMeters As Double, ByVal yMeters As Double, ByVal zMeters As Double) As String
    PointCoordsJson = "[" & FormatNumberInvariant(Mm(xMeters)) & "," & _
                            FormatNumberInvariant(Mm(yMeters)) & "," & _
                            FormatNumberInvariant(Mm(zMeters)) & "]"
End Function

Private Function VariantHasArrayItems(ByVal value As Variant) As Boolean
    On Error GoTo NoItems

    If IsEmpty(value) Then Exit Function
    VariantHasArrayItems = (UBound(value) >= LBound(value))
    Exit Function

NoItems:
    Err.Clear
    VariantHasArrayItems = False
End Function

Private Function FindFirstSketchSubFeature(ByVal feat As Object) As Object
    On Error GoTo NoSketch

    Dim subFeat As Object
    Set subFeat = feat.GetFirstSubFeature

    Do While Not subFeat Is Nothing
        If IsSketchFeature(subFeat) Then
            Set FindFirstSketchSubFeature = subFeat
            Exit Function
        End If

        Dim nestedSketch As Object
        Set nestedSketch = FindFirstSketchSubFeature(subFeat)
        If Not nestedSketch Is Nothing Then
            Set FindFirstSketchSubFeature = nestedSketch
            Exit Function
        End If

        Set subFeat = subFeat.GetNextSubFeature
    Loop

    Set FindFirstSketchSubFeature = Nothing
    Exit Function

NoSketch:
    Err.Clear
    Set FindFirstSketchSubFeature = Nothing
End Function

Private Function IsSketchFeature(ByVal feat As Object) As Boolean
    On Error GoTo NotSketch

    Dim typeName As String
    typeName = feat.GetTypeName2
    IsSketchFeature = (StrComp(typeName, "ProfileFeature", vbTextCompare) = 0 Or _
                       StrComp(typeName, "3DProfileFeature", vbTextCompare) = 0)
    Exit Function

NotSketch:
    Err.Clear
    IsSketchFeature = False
End Function

Private Function BrowseForFolder(ByVal prompt As String) As String
    Dim shellApp As Object
    Set shellApp = CreateObject("Shell.Application")

    Dim folder As Object
    Set folder = shellApp.BrowseForFolder(0, prompt, 0, 0)
    If folder Is Nothing Then
        BrowseForFolder = ""
    Else
        BrowseForFolder = folder.Self.Path
    End If
End Function

Private Function ReadSketchSegmentsJson(ByVal sketchFeature As Object) As String
    ReadSketchSegmentsJson = ReadSketchSegmentsJsonWithIndent(sketchFeature, "    ", "TubeCenterline sketch")
End Function

Private Function ReadSketchSegmentsJsonWithIndent(ByVal sketchFeature As Object, ByVal indent As String, ByVal contextLabel As String) As String
    Dim sketch As Object
    Set sketch = sketchFeature.GetSpecificFeature2
    If sketch Is Nothing Then
        Err.Raise vbObjectError + 103, , "Feature '" & sketchFeature.Name & "' is not a sketch."
    End If

    Dim segments As Variant
    segments = sketch.GetSketchSegments
    If IsEmpty(segments) Then
        Err.Raise vbObjectError + 104, , "Sketch '" & sketchFeature.Name & "' has no segments."
    End If

    Dim json As String
    Dim segmentJson As String
    Dim i As Long
    For i = LBound(segments) To UBound(segments)
        segmentJson = SketchSegmentJsonList(segments(i), sketchFeature.Name, CLng(i), indent, contextLabel)
        If Len(segmentJson) > 0 Then
            If Len(json) > 0 Then json = json & "," & vbCrLf
            json = json & segmentJson
        End If
    Next i

    If Len(json) = 0 Then
        Err.Raise vbObjectError + 104, , "Sketch '" & sketchFeature.Name & "' has no exportable line/arc/spline segments."
    End If

    ReadSketchSegmentsJsonWithIndent = json & vbCrLf
End Function

Private Function SketchSegmentJsonList(ByVal segment As Object, ByVal sketchName As String, ByVal segmentIndex As Long, ByVal indent As String, ByVal contextLabel As String) As String
    Dim segType As Long
    segType = SketchSegmentType(segment)

    If segType = swSketchLINE Then
        SketchSegmentJsonList = indent & SketchLineJson(segment)
    ElseIf segType = swSketchARC Then
        SketchSegmentJsonList = indent & SketchArcJson(segment)
    ElseIf segType = swSketchSPLINE Then
        SketchSegmentJsonList = SketchSplinePolylineJson(segment, sketchName, segmentIndex, indent, contextLabel)
    Else
        SketchSegmentJsonList = UnsupportedSegmentFallbackJson(segment, sketchName, segmentIndex, segType, indent, contextLabel)
    End If
End Function

Private Function SketchSegmentType(ByVal segment As Object) As Long
    On Error GoTo TypeNameFallback
    SketchSegmentType = CLng(segment.GetType)
    Exit Function

TypeNameFallback:
    Err.Clear
    Dim name As String
    name = TypeName(segment)
    If InStr(1, name, "SketchLine", vbTextCompare) > 0 Then
        SketchSegmentType = swSketchLINE
    ElseIf InStr(1, name, "SketchArc", vbTextCompare) > 0 Then
        SketchSegmentType = swSketchARC
    ElseIf InStr(1, name, "SketchSpline", vbTextCompare) > 0 Then
        SketchSegmentType = swSketchSPLINE
    Else
        SketchSegmentType = swSketchUNKNOWN
    End If
End Function

Private Function SketchSplinePolylineJson(ByVal spline As Object, ByVal sketchName As String, ByVal segmentIndex As Long, ByVal indent As String, ByVal contextLabel As String) As String
    On Error GoTo SplineFallback

    Dim points As Variant
    points = spline.GetPoints2
    If Not VariantHasArrayItems(points) Then GoTo SplineFallback

    Dim json As String
    Dim i As Long
    For i = LBound(points) To UBound(points) - 1
        If Not SketchPointsClose(points(i), points(i + 1)) Then
            If Len(json) > 0 Then json = json & "," & vbCrLf
            json = json & indent & SketchLineJsonFromPoints(points(i), points(i + 1))
        End If
    Next i

    If Len(json) = 0 Then GoTo SplineFallback

    AppendCenterlineWarning contextLabel & " '" & sketchName & "' segment " & CStr(segmentIndex) & " is a spline; exported as " & CStr(UBound(points) - LBound(points)) & " line chords."
    SketchSplinePolylineJson = json
    Exit Function

SplineFallback:
    Err.Clear
    SketchSplinePolylineJson = UnsupportedSegmentFallbackJson(spline, sketchName, segmentIndex, swSketchSPLINE, indent, contextLabel)
End Function

Private Function UnsupportedSegmentFallbackJson(ByVal segment As Object, ByVal sketchName As String, ByVal segmentIndex As Long, ByVal segType As Long, ByVal indent As String, ByVal contextLabel As String) As String
    On Error GoTo UnsupportedSegment

    Dim sp As Object
    Dim ep As Object
    Set sp = segment.GetStartPoint2
    Set ep = segment.GetEndPoint2

    If sp Is Nothing Or ep Is Nothing Then GoTo UnsupportedSegment
    If SketchPointsClose(sp, ep) Then
        AppendCenterlineWarning contextLabel & " '" & sketchName & "' skipped zero-length unsupported segment " & CStr(segmentIndex) & " type " & CStr(segType) & "."
        UnsupportedSegmentFallbackJson = ""
        Exit Function
    End If

    AppendCenterlineWarning contextLabel & " '" & sketchName & "' segment " & CStr(segmentIndex) & " has unsupported SolidWorks type " & CStr(segType) & " (" & TypeName(segment) & "); exported as a straight chord."
    UnsupportedSegmentFallbackJson = indent & SketchLineJsonFromPoints(sp, ep)
    Exit Function

UnsupportedSegment:
    Err.Raise vbObjectError + 105, , "Unsupported " & contextLabel & " segment type " & CStr(segType) & " (" & TypeName(segment) & ") at index " & CStr(segmentIndex) & ". Use line/arc geometry, or convert this segment to a spline with fit points so the macro can chord it."
End Function

Private Function SketchLineJson(ByVal line As Object) As String
    Dim sp As Object
    Dim ep As Object
    Set sp = line.GetStartPoint2
    Set ep = line.GetEndPoint2

    SketchLineJson = SketchLineJsonFromPoints(sp, ep)
End Function

Private Function SketchLineJsonFromPoints(ByVal sp As Object, ByVal ep As Object) As String
    SketchLineJsonFromPoints = "{""type"":""line"",""p1"":" & SketchPointJson(sp) & ",""p2"":" & SketchPointJson(ep) & "}"
End Function

Private Function SketchArcJson(ByVal arc As Object) As String
    Dim sp As Object
    Dim ep As Object
    Dim cp As Object
    Set sp = arc.GetStartPoint2
    Set ep = arc.GetEndPoint2
    Set cp = arc.GetCenterPoint2

    If PointsCloseMeters(sp.X, sp.Y, sp.Z, ep.X, ep.Y, ep.Z) Then
        SketchArcJson = "{""type"":""circle"",""center"":" & SketchPointJson(cp) & _
            ",""normal"":[0,0,1]" & _
            ",""radiusMm"":" & FormatNumberInvariant(Mm(arc.GetRadius)) & "}"
        Exit Function
    End If

    Dim startVec As Variant
    Dim endVec As Variant
    Dim midVec As Variant
    Dim normalVec As Variant
    startVec = UnitVector(sp.X - cp.X, sp.Y - cp.Y, sp.Z - cp.Z)
    endVec = UnitVector(ep.X - cp.X, ep.Y - cp.Y, ep.Z - cp.Z)
    midVec = UnitVector(CDbl(startVec(0)) + CDbl(endVec(0)), CDbl(startVec(1)) + CDbl(endVec(1)), CDbl(startVec(2)) + CDbl(endVec(2)))
    normalVec = UnitVector(CDbl(startVec(1)) * CDbl(endVec(2)) - CDbl(startVec(2)) * CDbl(endVec(1)), _
                           CDbl(startVec(2)) * CDbl(endVec(0)) - CDbl(startVec(0)) * CDbl(endVec(2)), _
                           CDbl(startVec(0)) * CDbl(endVec(1)) - CDbl(startVec(1)) * CDbl(endVec(0)))

    If IsEmpty(midVec) Then
        midVec = PerpendicularVector(startVec, normalVec)
    End If
    If IsEmpty(normalVec) Then
        normalVec = Array(0#, 0#, 1#)
    End If

    Dim radius As Double
    radius = arc.GetRadius

    Dim midPoint(2) As Double
    midPoint(0) = cp.X + radius * CDbl(midVec(0))
    midPoint(1) = cp.Y + radius * CDbl(midVec(1))
    midPoint(2) = cp.Z + radius * CDbl(midVec(2))

    SketchArcJson = "{""type"":""arc"",""p1"":" & SketchPointJson(sp) & _
        ",""p2"":" & PointJson(midPoint) & _
        ",""p3"":" & SketchPointJson(ep) & _
        ",""center"":" & SketchPointJson(cp) & _
        ",""normal"":[" & FormatNumberInvariant(CDbl(normalVec(0))) & "," & FormatNumberInvariant(CDbl(normalVec(1))) & "," & FormatNumberInvariant(CDbl(normalVec(2))) & "]" & _
        ",""radiusMm"":" & FormatNumberInvariant(Mm(radius)) & "}"
End Function

Private Function PointsCloseMeters(ByVal ax As Double, ByVal ay As Double, ByVal az As Double, _
                                   ByVal bx As Double, ByVal by As Double, ByVal bz As Double) As Boolean
    Dim dx As Double
    Dim dy As Double
    Dim dz As Double
    dx = ax - bx
    dy = ay - by
    dz = az - bz
    PointsCloseMeters = (Sqr(dx * dx + dy * dy + dz * dz) <= 0.000000001)
End Function

Private Function SketchPointsClose(ByVal a As Object, ByVal b As Object) As Boolean
    SketchPointsClose = PointsCloseMeters(a.X, a.Y, a.Z, b.X, b.Y, b.Z)
End Function

Private Function SketchPointJson(ByVal point As Object) As String
    SketchPointJson = "[" & FormatNumberInvariant(Mm(point.X)) & "," & _
                            FormatNumberInvariant(Mm(point.Y)) & "," & _
                            FormatNumberInvariant(Mm(point.Z)) & "]"
End Function

Private Function UnitVector(ByVal x As Double, ByVal y As Double, ByVal z As Double) As Variant
    Dim length As Double
    length = Sqr(x * x + y * y + z * z)
    If length < 0.000000000001 Then
        UnitVector = Empty
    Else
        UnitVector = Array(x / length, y / length, z / length)
    End If
End Function

Private Function PerpendicularVector(ByVal startVec As Variant, ByVal normalVec As Variant) As Variant
    If IsEmpty(normalVec) Then
        PerpendicularVector = Empty
        Exit Function
    End If

    PerpendicularVector = UnitVector(CDbl(normalVec(1)) * CDbl(startVec(2)) - CDbl(normalVec(2)) * CDbl(startVec(1)), _
                                     CDbl(normalVec(2)) * CDbl(startVec(0)) - CDbl(normalVec(0)) * CDbl(startVec(2)), _
                                     CDbl(normalVec(0)) * CDbl(startVec(1)) - CDbl(normalVec(1)) * CDbl(startVec(0)))
End Function
