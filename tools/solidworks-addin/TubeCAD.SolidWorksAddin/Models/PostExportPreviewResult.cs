namespace TubeCAD.SolidWorksAddin.Models
{
    public class PostExportPreviewResult
    {
        public bool Success { get; set; }
        public string Action { get; set; } = "";
        public string ErrorMessage { get; set; } = "";
        public string DocumentTitle { get; set; } = "";
        public string DocumentPath { get; set; } = "";
        public int SolidWorksErrors { get; set; }
        public int SolidWorksWarnings { get; set; }
    }
}
