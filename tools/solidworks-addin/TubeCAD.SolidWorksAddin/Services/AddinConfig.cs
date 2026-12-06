using System;
using System.Collections.Generic;
using System.IO;
using System.Reflection;

namespace TubeCAD.SolidWorksAddin.Services
{
    public class AddinConfig
    {
        public string WorkerExePath { get; set; } = "";
        public string DefaultOutputRoot { get; set; } = "";
        public List<string> WorkerDependencyPaths { get; } = new List<string>();

        public static AddinConfig Load()
        {
            var config = new AddinConfig
            {
                WorkerExePath = @"E:\DEV_CONTEXT_PROJECTs\stl_CAD\build\bin\Release\tubecad_worker.exe",
                DefaultOutputRoot = @"E:\DEV_CONTEXT_PROJECTs\stl_CAD\debug_output\solidworks_addin"
            };
            config.WorkerDependencyPaths.Add(@"E:\DEV_CONTEXT_PROJECTs\stl_CAD\build\bin\Release");
            config.WorkerDependencyPaths.Add(@"C:\Users\brand\miniconda3\Library\bin");
            config.WorkerDependencyPaths.Add(@"C:\OpenCASCADE\occt-vc144-64\win64\vc14\bin");

            string assemblyDir = Path.GetDirectoryName(Assembly.GetExecutingAssembly().Location) ?? "";
            string configPath = Path.Combine(assemblyDir, "TubeCAD.SolidWorksAddin.config");
            if (!File.Exists(configPath))
            {
                return config;
            }

            foreach (string rawLine in File.ReadAllLines(configPath))
            {
                string line = rawLine.Trim();
                if (line.Length == 0 || line.StartsWith("#", StringComparison.Ordinal))
                {
                    continue;
                }

                int equals = line.IndexOf('=');
                if (equals <= 0)
                {
                    continue;
                }

                string key = line.Substring(0, equals).Trim();
                string value = line.Substring(equals + 1).Trim();
                if (key.Equals("workerExePath", StringComparison.OrdinalIgnoreCase))
                {
                    config.WorkerExePath = value;
                }
                else if (key.Equals("defaultOutputRoot", StringComparison.OrdinalIgnoreCase))
                {
                    config.DefaultOutputRoot = value;
                }
                else if (key.Equals("workerDependencyPath", StringComparison.OrdinalIgnoreCase))
                {
                    AddDependencyPath(config, value);
                }
                else if (key.Equals("workerDependencyPaths", StringComparison.OrdinalIgnoreCase))
                {
                    foreach (string part in value.Split(new[] { ';' }, StringSplitOptions.RemoveEmptyEntries))
                    {
                        AddDependencyPath(config, part.Trim());
                    }
                }
            }

            return config;
        }

        private static void AddDependencyPath(AddinConfig config, string path)
        {
            if (string.IsNullOrWhiteSpace(path))
            {
                return;
            }
            if (!config.WorkerDependencyPaths.Exists(p => p.Equals(path, StringComparison.OrdinalIgnoreCase)))
            {
                config.WorkerDependencyPaths.Add(path);
            }
        }
    }
}
