using System;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;
using SolidWorks.Interop.sldworks;
using SolidWorks.Interop.swpublished;
using SolidWorks.Interop.swconst;
using SolidWorksTools.File;
using TubeCAD.SolidWorksAddin.Forms;
using TubeCAD.SolidWorksAddin.Services;

namespace TubeCAD.SolidWorksAddin
{
    [ComVisible(true)]
    [Guid("E652549A-D95C-4CD4-B65B-6B5A40AE64AC")]
    [InterfaceType(ComInterfaceType.InterfaceIsDual)]
    public interface ITubeCadAddinSmokeTest
    {
        string ExportActivePartForSmokeTest(string outputFolder);
        string ExportActivePartAndRunWorkerForSmokeTest(string outputFolder);
    }

    [ComVisible(true)]
    [Guid("7C42A60E-7E29-48F2-A7B4-3E2CBB3B4A31")]
    [ProgId("TubeCAD.SolidWorksAddin.SwAddin")]
    [ClassInterface(ClassInterfaceType.AutoDual)]
    public class SwAddin : ISwAddin, ITubeCadAddinSmokeTest
    {
        private SldWorks _solidWorksApp;
        private PayloadExportService _payloadExportService;
        private TubeCadWorkerService _workerService;
        private SolidWorksPreviewService _previewService;
        private AddinConfig _config;
        private ICommandManager _commandManager;
        private BitmapHandler _bitmapHandler;
        private string _smallIconPath;
        private string _largeIconPath;
        private int _cookie;
        private const int CommandGroupId = 270509;
        private const int ExportCommandUserId = 101;

        public bool ConnectToSW(object ThisSW, int Cookie)
        {
            try
            {
                WriteSmokeLog("ConnectToSW enter cookie=" + Cookie);
                _solidWorksApp = ThisSW as SldWorks;
                _cookie = Cookie;
                WriteSmokeLog("ConnectToSW cast app=" + (_solidWorksApp != null));

                if (_solidWorksApp == null)
                {
                    return false;
                }

                try
                {
                    bool callbackOk2 = _solidWorksApp.SetAddinCallbackInfo2(0L, this, _cookie);
                    WriteSmokeLog("SetAddinCallbackInfo2=" + callbackOk2);
                }
                catch (Exception ex)
                {
                    WriteSmokeLog("SetAddinCallbackInfo2 exception=" + ex.GetType().Name + ": " + ex.Message);
                    bool callbackOk = _solidWorksApp.SetAddinCallbackInfo(0, this, _cookie);
                    WriteSmokeLog("SetAddinCallbackInfo fallback=" + callbackOk);
                }

                _config = AddinConfig.Load();
                _payloadExportService = new PayloadExportService(_solidWorksApp);
                _workerService = new TubeCadWorkerService();
                _previewService = new SolidWorksPreviewService(_solidWorksApp, WriteSmokeLog);
                AddCommandUi();
                WriteSmokeLog("ConnectToSW done");
                return true;
            }
            catch (Exception ex)
            {
                WriteSmokeLog("ConnectToSW exception=" + ex.GetType().Name + ": " + ex.Message);
                return false;
            }
        }

        public bool DisconnectFromSW()
        {
            WriteSmokeLog("DisconnectFromSW");
            _solidWorksApp = null;
            _payloadExportService = null;
            _workerService = null;
            _previewService = null;
            _config = null;
            _commandManager = null;
            try
            {
                _bitmapHandler?.CleanFiles();
                _bitmapHandler?.Dispose();
            }
            catch
            {
                // Icon temp-file cleanup must not block SolidWorks unload.
            }

            _bitmapHandler = null;
            _smallIconPath = null;
            _largeIconPath = null;
            _cookie = 0;
            return true;
        }

        public void OnExportStraightTube()
        {
            try
            {
                if (_payloadExportService == null || _workerService == null)
                {
                    System.Windows.Forms.MessageBox.Show("TubeCAD add-in services are not connected.", "TubeCAD");
                    return;
                }

                using (var dialog = new ExportDialog(_payloadExportService, _workerService, _previewService, _config ?? AddinConfig.Load()))
                {
                    dialog.ShowDialog();
                }
            }
            catch (Exception ex)
            {
                WriteSmokeLog("OnExportStraightTube exception=" + ex.GetType().Name + ": " + ex.Message);
                System.Windows.Forms.MessageBox.Show(ex.Message, "TubeCAD Export Straight Tube");
            }
        }

        public int IsExportStraightTubeEnabled()
        {
            return _payloadExportService != null && _workerService != null ? 1 : 0;
        }

        public string ExportActivePartForSmokeTest(string outputFolder)
        {
            if (_payloadExportService == null)
            {
                return "{\"success\":false,\"errorMessage\":\"Payload export service is not connected.\"}";
            }

            var result = _payloadExportService.ExportActivePart(outputFolder);
            return "{"
                + "\"success\":" + (result.Success ? "true" : "false")
                + ",\"errorMessage\":\"" + EscapeJson(result.ErrorMessage) + "\""
                + ",\"outputFolder\":\"" + EscapeJson(result.OutputFolder) + "\""
                + ",\"metadataPath\":\"" + EscapeJson(result.MetadataPath) + "\""
                + ",\"stepPath\":\"" + EscapeJson(result.StepPath) + "\""
                + ",\"centerlineSegmentCount\":" + result.CenterlineSegmentCount
                + ",\"notchCount\":" + result.NotchCount
                + "}";
        }

        public string ExportActivePartAndRunWorkerForSmokeTest(string outputFolder)
        {
            if (_payloadExportService == null || _workerService == null)
            {
                return "{\"success\":false,\"errorMessage\":\"TubeCAD add-in services are not connected.\"}";
            }

            string root = string.IsNullOrWhiteSpace(outputFolder)
                ? AddinConfig.Load().DefaultOutputRoot
                : outputFolder;
            string payloadFolder = Path.Combine(root, "payload");
            string workerOutputFolder = Path.Combine(root, "worker");

            var payload = _payloadExportService.ExportActivePart(payloadFolder);
            if (!payload.Success)
            {
                return "{"
                    + "\"success\":false"
                    + ",\"stage\":\"payload\""
                    + ",\"errorMessage\":\"" + EscapeJson(payload.ErrorMessage) + "\""
                    + ",\"payloadFolder\":\"" + EscapeJson(payload.OutputFolder) + "\""
                    + "}";
            }

            var config = AddinConfig.Load();
            var worker = _workerService.Run(
                config.WorkerExePath,
                payload.OutputFolder,
                workerOutputFolder,
                config.WorkerDependencyPaths);
            return "{"
                + "\"success\":" + (worker.Success ? "true" : "false")
                + ",\"stage\":\"worker\""
                + ",\"errorMessage\":\"" + EscapeJson(worker.ErrorMessage) + "\""
                + ",\"payloadFolder\":\"" + EscapeJson(payload.OutputFolder) + "\""
                + ",\"workerOutputFolder\":\"" + EscapeJson(worker.OutputFolder) + "\""
                + ",\"straightStepPath\":\"" + EscapeJson(worker.StraightStepPath) + "\""
                + ",\"straightReportPath\":\"" + EscapeJson(worker.StraightReportPath) + "\""
                + ",\"camSafeStep\":" + (worker.CamSafeStep ? "true" : "false")
                + ",\"camSafeFaceCount\":" + worker.CamSafeFaceCount
                + ",\"camSafeCylindricalSurfaceCount\":" + worker.CamSafeCylindricalSurfaceCount
                + ",\"notchCount\":" + worker.NotchCount
                + ",\"exitCode\":" + worker.ExitCode
                + "}";
        }

        [ComRegisterFunction]
        public static void RegisterFunction(Type type)
        {
            // SolidWorks reads this key to list and load the add-in.
            SolidWorksAddinRegistration.Register(type.GUID);
        }

        [ComUnregisterFunction]
        public static void UnregisterFunction(Type type)
        {
            SolidWorksAddinRegistration.Unregister(type.GUID);
        }

        private static string EscapeJson(string value)
        {
            return (value ?? "")
                .Replace("\\", "\\\\")
                .Replace("\"", "\\\"")
                .Replace("\r", "\\r")
                .Replace("\n", "\\n");
        }

        private static void WriteSmokeLog(string message)
        {
            try
            {
                File.AppendAllText(
                    @"E:\DEV_CONTEXT_PROJECTs\stl_CAD\debug_output\solidworks_addin_smoke.log",
                    DateTime.Now.ToString("s") + " " + message + System.Environment.NewLine);
            }
            catch
            {
                // Never block SolidWorks add-in load because diagnostic logging failed.
            }
        }

        private void AddCommandUi()
        {
            try
            {
                _commandManager = _solidWorksApp.GetCommandManager(_cookie);
                int errors = 0;
                ICommandGroup group = _commandManager.CreateCommandGroup2(
                    CommandGroupId,
                    "TubeCAD",
                    "TubeCAD straight tube export",
                    "TubeCAD",
                    -1,
                    true,
                    ref errors);
                WriteSmokeLog("CreateCommandGroup2 errors=" + errors);
                ConfigureCommandIcons(group);

                int commandIndex = group.AddCommandItem2(
                    "Export Straight Tube",
                    -1,
                    "Export current SolidWorks tube to TubeCAD straight STEP",
                    "Export Straight Tube",
                    0,
                    nameof(OnExportStraightTube),
                    nameof(IsExportStraightTubeEnabled),
                    ExportCommandUserId,
                    (int)swCommandItemType_e.swMenuItem | (int)swCommandItemType_e.swToolbarItem);
                WriteSmokeLog("AddCommandItem2 commandIndex=" + commandIndex);

                group.HasMenu = true;
                group.HasToolbar = true;
                bool activateOk = group.Activate();
                int commandId = commandIndex >= 0 ? group.CommandID[commandIndex] : 0;
                WriteSmokeLog("CommandGroup Activate=" + activateOk
                    + " items=" + group.NumberOfGroupItems
                    + " toolbarId=" + group.ToolbarId
                    + " commandId=" + commandId
                    + " smallIcon=" + _smallIconPath
                    + " largeIcon=" + _largeIconPath);

                AddClassicMenuFallback();
                AddCommandTab(group, commandId);
                WriteSmokeLog("AddCommandUi done");
            }
            catch (Exception ex)
            {
                WriteSmokeLog("AddCommandUi exception=" + ex.GetType().Name + ": " + ex.Message);
            }
        }

        private void ConfigureCommandIcons(ICommandGroup group)
        {
            _bitmapHandler?.CleanFiles();
            _bitmapHandler?.Dispose();
            _bitmapHandler = new BitmapHandler();
            Assembly assembly = Assembly.GetExecutingAssembly();
            _smallIconPath = _bitmapHandler.CreateFileFromResourceBitmap(
                "TubeCAD.SolidWorksAddin.Icons.TubeCadSmall.bmp",
                assembly);
            _largeIconPath = _bitmapHandler.CreateFileFromResourceBitmap(
                "TubeCAD.SolidWorksAddin.Icons.TubeCadLarge.bmp",
                assembly);

            group.SmallIconList = _smallIconPath;
            group.LargeIconList = _largeIconPath;
            group.SmallMainIcon = _smallIconPath;
            group.LargeMainIcon = _largeIconPath;
            WriteSmokeLog("ConfigureCommandIcons smallExists=" + File.Exists(_smallIconPath)
                + " largeExists=" + File.Exists(_largeIconPath));
        }

        private void AddClassicMenuFallback()
        {
            try
            {
                int menuId = _solidWorksApp.AddMenu((int)swDocumentTypes_e.swDocPART, "TubeCAD", -1);
                int itemId = _solidWorksApp.AddMenuItem5(
                    (int)swDocumentTypes_e.swDocPART,
                    _cookie,
                    "Export Straight Tube@TubeCAD",
                    -1,
                    nameof(OnExportStraightTube),
                    nameof(IsExportStraightTubeEnabled),
                    "Export current SolidWorks tube to TubeCAD straight STEP",
                    _smallIconPath);

                WriteSmokeLog("AddClassicMenuFallback menuId=" + menuId
                    + " itemId=" + itemId);
            }
            catch (Exception ex)
            {
                WriteSmokeLog("AddClassicMenuFallback exception=" + ex.GetType().Name + ": " + ex.Message);
            }
        }

        private void AddCommandTab(ICommandGroup group, int commandId)
        {
            try
            {
                CommandTab existing = _commandManager.GetCommandTab((int)swDocumentTypes_e.swDocPART, "TubeCAD");
                if (existing != null)
                {
                    _commandManager.RemoveCommandTab(existing);
                }

                CommandTab tab = _commandManager.AddCommandTab((int)swDocumentTypes_e.swDocPART, "TubeCAD");
                CommandTabBox box = tab.AddCommandTabBox();
                int[] commandIds = { commandId, group.ToolbarId };
                int[] textTypes =
                {
                    (int)swCommandTabButtonTextDisplay_e.swCommandTabButton_TextBelow,
                    (int)swCommandTabButtonTextDisplay_e.swCommandTabButton_TextBelow
                };
                bool addCommandsOk = box.AddCommands(commandIds, textTypes);
                WriteSmokeLog("AddCommandTab commandId=" + commandId
                    + " toolbarId=" + group.ToolbarId
                    + " addCommandsOk=" + addCommandsOk);
            }
            catch (Exception ex)
            {
                WriteSmokeLog("AddCommandTab exception=" + ex.GetType().Name + ": " + ex.Message);
            }
        }
    }
}
