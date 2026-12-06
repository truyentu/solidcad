using System;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Text;
using System.Threading.Tasks;
using System.Windows.Forms;
using TubeCAD.SolidWorksAddin.Models;
using TubeCAD.SolidWorksAddin.Services;

namespace TubeCAD.SolidWorksAddin.Forms
{
    public class ExportDialog : Form
    {
        private readonly PayloadExportService _payloadExportService;
        private readonly TubeCadWorkerService _workerService;
        private readonly SolidWorksPreviewService _previewService;
        private readonly AddinConfig _config;
        private readonly TextBox _outputTextBox = new TextBox();
        private readonly Button _browseButton = new Button();
        private readonly Button _exportButton = new Button();
        private readonly Button _openFolderButton = new Button();
        private readonly RadioButton _openNewPartRadio = new RadioButton();
        private readonly RadioButton _importCurrentPartRadio = new RadioButton();
        private readonly RadioButton _noPreviewRadio = new RadioButton();
        private readonly TextBox _statusTextBox = new TextBox();
        private readonly Label _payloadLabel = new Label();
        private readonly Label _notchLabel = new Label();
        private readonly Label _camSafeLabel = new Label();
        private readonly Label _faceLabel = new Label();
        private readonly Label _stepLabel = new Label();

        public ExportDialog(PayloadExportService payloadExportService,
                            TubeCadWorkerService workerService,
                            SolidWorksPreviewService previewService,
                            AddinConfig config)
        {
            _payloadExportService = payloadExportService;
            _workerService = workerService;
            _previewService = previewService;
            _config = config;
            InitializeComponent();
        }

        private void InitializeComponent()
        {
            Text = "TubeCAD Export Straight Tube";
            StartPosition = FormStartPosition.CenterScreen;
            MinimumSize = new Size(820, 560);
            Size = new Size(920, 640);

            var root = new TableLayoutPanel
            {
                Dock = DockStyle.Fill,
                ColumnCount = 3,
                RowCount = 10,
                Padding = new Padding(12)
            };
            root.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 110));
            root.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
            root.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 110));
            Controls.Add(root);

            root.Controls.Add(new Label { Text = "Output folder", AutoSize = true, Anchor = AnchorStyles.Left }, 0, 0);
            _outputTextBox.Text = Path.Combine(_config.DefaultOutputRoot, DateTime.Now.ToString("yyyyMMdd_HHmmss"));
            _outputTextBox.Anchor = AnchorStyles.Left | AnchorStyles.Right;
            root.Controls.Add(_outputTextBox, 1, 0);
            _browseButton.Text = "Browse...";
            _browseButton.Click += OnBrowse;
            root.Controls.Add(_browseButton, 2, 0);

            _exportButton.Text = "Export Straight Tube";
            _exportButton.Height = 34;
            _exportButton.Click += OnExport;
            root.Controls.Add(_exportButton, 1, 1);

            _openFolderButton.Text = "Open Folder";
            _openFolderButton.Height = 34;
            _openFolderButton.Enabled = false;
            _openFolderButton.Click += OnOpenFolder;
            root.Controls.Add(_openFolderButton, 2, 1);

            var previewGroup = new GroupBox
            {
                Text = "After export preview",
                Dock = DockStyle.Fill,
                Height = 86
            };
            var previewFlow = new FlowLayoutPanel
            {
                Dock = DockStyle.Fill,
                FlowDirection = FlowDirection.TopDown,
                WrapContents = false,
                Padding = new Padding(8, 4, 4, 4)
            };
            _openNewPartRadio.Text = "Open as new part";
            _openNewPartRadio.Checked = true;
            _openNewPartRadio.AutoSize = true;
            _importCurrentPartRadio.Text = "Import preview into current part (modifies document)";
            _importCurrentPartRadio.AutoSize = true;
            _noPreviewRadio.Text = "No SolidWorks preview";
            _noPreviewRadio.AutoSize = true;
            previewFlow.Controls.Add(_openNewPartRadio);
            previewFlow.Controls.Add(_importCurrentPartRadio);
            previewFlow.Controls.Add(_noPreviewRadio);
            previewGroup.Controls.Add(previewFlow);
            root.Controls.Add(previewGroup, 1, 2);
            root.SetColumnSpan(previewGroup, 2);

            AddResultRow(root, 3, "Payload", _payloadLabel);
            AddResultRow(root, 4, "Notches", _notchLabel);
            AddResultRow(root, 5, "CAM-safe STEP", _camSafeLabel);
            AddResultRow(root, 6, "Faces", _faceLabel);
            AddResultRow(root, 7, "Straight STEP", _stepLabel);

            root.Controls.Add(new Label { Text = "Status", AutoSize = true, Anchor = AnchorStyles.Left | AnchorStyles.Top }, 0, 8);
            _statusTextBox.Multiline = true;
            _statusTextBox.ScrollBars = ScrollBars.Both;
            _statusTextBox.ReadOnly = true;
            _statusTextBox.WordWrap = false;
            _statusTextBox.Dock = DockStyle.Fill;
            root.Controls.Add(_statusTextBox, 1, 8);
            root.SetColumnSpan(_statusTextBox, 2);
            root.RowStyles.Add(new RowStyle(SizeType.Absolute, 32));
            root.RowStyles.Add(new RowStyle(SizeType.Absolute, 44));
            root.RowStyles.Add(new RowStyle(SizeType.Absolute, 86));
            root.RowStyles.Add(new RowStyle(SizeType.Absolute, 30));
            root.RowStyles.Add(new RowStyle(SizeType.Absolute, 30));
            root.RowStyles.Add(new RowStyle(SizeType.Absolute, 30));
            root.RowStyles.Add(new RowStyle(SizeType.Absolute, 44));
            root.RowStyles.Add(new RowStyle(SizeType.Absolute, 44));
            root.RowStyles.Add(new RowStyle(SizeType.Percent, 100));

            AppendStatus("Ready.");
            AppendStatus("Worker: " + _config.WorkerExePath);
        }

        private static void AddResultRow(TableLayoutPanel root, int row, string label, Label valueLabel)
        {
            root.Controls.Add(new Label { Text = label, AutoSize = true, Anchor = AnchorStyles.Left }, 0, row);
            valueLabel.Text = "-";
            valueLabel.AutoEllipsis = true;
            valueLabel.Anchor = AnchorStyles.Left | AnchorStyles.Right;
            root.Controls.Add(valueLabel, 1, row);
            root.SetColumnSpan(valueLabel, 2);
        }

        private void OnBrowse(object sender, EventArgs e)
        {
            using (var dialog = new FolderBrowserDialog())
            {
                dialog.Description = "Select TubeCAD output folder";
                dialog.SelectedPath = Directory.Exists(_outputTextBox.Text)
                    ? _outputTextBox.Text
                    : _config.DefaultOutputRoot;
                if (dialog.ShowDialog(this) == DialogResult.OK)
                {
                    _outputTextBox.Text = dialog.SelectedPath;
                }
            }
        }

        private async void OnExport(object sender, EventArgs e)
        {
            string rootFolder = _outputTextBox.Text.Trim();
            string payloadFolder = Path.Combine(rootFolder, "payload");
            string workerFolder = Path.Combine(rootFolder, "worker");

            _exportButton.Enabled = false;
            _browseButton.Enabled = false;
            _openFolderButton.Enabled = false;
            Cursor = Cursors.WaitCursor;
            ClearResults();

            try
            {
                AppendStatus("Exporting SolidWorks payload...");
                System.Windows.Forms.Application.DoEvents();
                PayloadExportResult payload = _payloadExportService.ExportActivePart(payloadFolder);
                _payloadLabel.Text = payload.Success ? "success" : "failed";
                _notchLabel.Text = payload.NotchCount.ToString();
                if (!payload.Success)
                {
                    AppendStatus("Payload export failed: " + payload.ErrorMessage);
                    MessageBox.Show(this, payload.ErrorMessage, "TubeCAD Payload Export", MessageBoxButtons.OK, MessageBoxIcon.Error);
                    return;
                }

                AppendStatus("Payload metadata: " + payload.MetadataPath);
                AppendStatus("Running TubeCAD worker...");
                System.Windows.Forms.Application.DoEvents();
                WorkerResult worker = await Task.Run(() => _workerService.Run(
                    _config.WorkerExePath,
                    payload.OutputFolder,
                    workerFolder,
                    _config.WorkerDependencyPaths));
                ShowWorkerResult(worker);

                if (!worker.Success)
                {
                    MessageBox.Show(this, worker.ErrorMessage, "TubeCAD Worker", MessageBoxButtons.OK, MessageBoxIcon.Error);
                    return;
                }

                AppendStatus("Done.");
                if (_previewService != null && !_noPreviewRadio.Checked)
                {
                    PostExportPreviewResult preview;
                    if (_importCurrentPartRadio.Checked)
                    {
                        DialogResult confirm = MessageBox.Show(
                            this,
                            "Import preview into the current part will modify the active SolidWorks document. Continue?",
                            "TubeCAD Preview Import",
                            MessageBoxButtons.YesNo,
                            MessageBoxIcon.Warning);
                        if (confirm != DialogResult.Yes)
                        {
                            AppendStatus("Preview import skipped by user.");
                            _openFolderButton.Enabled = true;
                            return;
                        }

                        AppendStatus("Importing straight preview into current part...");
                        preview = _previewService.ImportStepIntoCurrentPart(worker.StraightStepPath);
                    }
                    else
                    {
                        AppendStatus("Opening straight STEP in SolidWorks...");
                        preview = _previewService.OpenStepAsNewPart(worker.StraightStepPath);
                    }

                    if (preview.Success)
                    {
                        AppendStatus("Preview action succeeded: " + preview.Action + " " + preview.DocumentTitle);
                        if (!string.IsNullOrWhiteSpace(preview.ErrorMessage))
                        {
                            AppendStatus("Preview note: " + preview.ErrorMessage);
                        }
                    }
                    else
                    {
                        AppendStatus("Preview action failed: " + preview.ErrorMessage);
                        MessageBox.Show(this, preview.ErrorMessage, "TubeCAD Preview", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                    }
                }

                _openFolderButton.Enabled = true;
            }
            finally
            {
                Cursor = Cursors.Default;
                _exportButton.Enabled = true;
                _browseButton.Enabled = true;
            }
        }

        private void ShowWorkerResult(WorkerResult worker)
        {
            _camSafeLabel.Text = worker.CamSafeStep ? "true" : "false";
            _faceLabel.Text = $"{worker.CamSafeFaceCount} faces, {worker.CamSafeCylindricalSurfaceCount} cylindrical";
            _notchLabel.Text = worker.NotchCount.ToString();
            _stepLabel.Text = worker.StraightStepPath;

            AppendStatus("Worker success: " + worker.Success);
            AppendStatus("Worker exit code: " + worker.ExitCode);
            AppendStatus("camSafeStep: " + worker.CamSafeStep);
            AppendStatus("straight.step: " + worker.StraightStepPath);
            if (!string.IsNullOrEmpty(worker.ErrorMessage))
            {
                AppendStatus("Error: " + worker.ErrorMessage);
            }
            if (worker.Warnings.Count > 0)
            {
                AppendStatus("Warnings:");
                foreach (string warning in worker.Warnings)
                {
                    AppendStatus("  - " + warning);
                }
            }
        }

        private void OnOpenFolder(object sender, EventArgs e)
        {
            string folder = _outputTextBox.Text.Trim();
            if (Directory.Exists(folder))
            {
                Process.Start("explorer.exe", folder);
            }
        }

        private void ClearResults()
        {
            _payloadLabel.Text = "-";
            _notchLabel.Text = "-";
            _camSafeLabel.Text = "-";
            _faceLabel.Text = "-";
            _stepLabel.Text = "-";
            _statusTextBox.Clear();
        }

        private void AppendStatus(string message)
        {
            _statusTextBox.AppendText(DateTime.Now.ToString("HH:mm:ss") + "  " + message + Environment.NewLine);
        }
    }
}
