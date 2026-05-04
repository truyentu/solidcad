using System.Collections.Generic;

namespace TubeCAD.SolidWorksAddin.Models
{
    public class PayloadExportResult
    {
        public bool Success { get; set; }
        public string ErrorMessage { get; set; } = "";
        public string OutputFolder { get; set; } = "";
        public string MetadataPath { get; set; } = "";
        public string StepPath { get; set; } = "";
        public int CenterlineSegmentCount { get; set; }
        public int NotchCount { get; set; }
        public List<string> Warnings { get; } = new List<string>();
    }
}
