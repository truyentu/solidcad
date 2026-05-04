using System.Collections.Generic;

namespace TubeCAD.SolidWorksAddin.Models
{
    public class WorkerResult
    {
        public bool Success { get; set; }
        public string ErrorMessage { get; set; } = "";
        public string InputFolder { get; set; } = "";
        public string OutputFolder { get; set; } = "";
        public string StraightStepPath { get; set; } = "";
        public string StraightReportPath { get; set; } = "";
        public bool CamSafeStep { get; set; }
        public int CamSafeFaceCount { get; set; }
        public int CamSafeCylindricalSurfaceCount { get; set; }
        public int NotchCount { get; set; }
        public List<string> Warnings { get; set; } = new List<string>();
        public int ExitCode { get; set; }
        public string StandardOutput { get; set; } = "";
        public string StandardError { get; set; } = "";
    }
}
