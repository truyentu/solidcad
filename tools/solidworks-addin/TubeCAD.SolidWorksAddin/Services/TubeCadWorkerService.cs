using System;
using System.Collections;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Web.Script.Serialization;
using TubeCAD.SolidWorksAddin.Models;

namespace TubeCAD.SolidWorksAddin.Services
{
    public class TubeCadWorkerService
    {
        public WorkerResult Run(string workerExePath,
                                string inputFolder,
                                string outputFolder,
                                IEnumerable<string> dependencyPaths = null)
        {
            if (string.IsNullOrWhiteSpace(workerExePath) || !File.Exists(workerExePath))
            {
                return new WorkerResult
                {
                    Success = false,
                    ErrorMessage = "Worker executable not found: " + workerExePath,
                    InputFolder = inputFolder ?? "",
                    OutputFolder = outputFolder ?? ""
                };
            }

            Directory.CreateDirectory(outputFolder);
            string resultPath = Path.Combine(outputFolder, "worker_result.json");
            string workerDir = Path.GetDirectoryName(workerExePath) ?? "";
            var psi = new ProcessStartInfo
            {
                FileName = workerExePath,
                Arguments = $"--input \"{inputFolder}\" --output \"{outputFolder}\" --mode solidworks-payload-straight --write-step --write-report",
                UseShellExecute = false,
                CreateNoWindow = true,
                RedirectStandardOutput = true,
                RedirectStandardError = true
            };
            if (!string.IsNullOrWhiteSpace(workerDir))
            {
                psi.WorkingDirectory = workerDir;
            }
            ConfigureWorkerEnvironment(psi, workerDir, dependencyPaths);

            using (Process process = Process.Start(psi))
            {
                if (process == null)
                {
                    return new WorkerResult
                    {
                        Success = false,
                        ErrorMessage = "Failed to start TubeCAD worker.",
                        InputFolder = inputFolder ?? "",
                        OutputFolder = outputFolder ?? ""
                    };
                }

                string stdout = process.StandardOutput.ReadToEnd();
                string stderr = process.StandardError.ReadToEnd();
                process.WaitForExit();

                if (!File.Exists(resultPath))
                {
                    WriteLaunchLog(outputFolder, workerExePath, psi, process.ExitCode, stdout, stderr);
                    return new WorkerResult
                    {
                        Success = false,
                        ErrorMessage = "Worker did not write worker_result.json.",
                        InputFolder = inputFolder ?? "",
                        OutputFolder = outputFolder ?? "",
                        ExitCode = process.ExitCode,
                        StandardOutput = stdout,
                        StandardError = stderr
                    };
                }

                WorkerResult parsed = ParseWorkerResult(File.ReadAllText(resultPath));
                parsed.ExitCode = process.ExitCode;
                parsed.StandardOutput = stdout;
                parsed.StandardError = stderr;
                if (process.ExitCode != 0 && parsed.Success)
                {
                    parsed.Success = false;
                    parsed.ErrorMessage = "Worker exited with code " + process.ExitCode + ".";
                }
                return parsed;
            }
        }

        private static void ConfigureWorkerEnvironment(ProcessStartInfo psi,
                                                       string workerDir,
                                                       IEnumerable<string> dependencyPaths)
        {
            var pathParts = new List<string>();
            AddPath(pathParts, workerDir);
            if (dependencyPaths != null)
            {
                foreach (string dependencyPath in dependencyPaths)
                {
                    AddPath(pathParts, dependencyPath);
                }
            }

            string existingPath = psi.EnvironmentVariables["PATH"] ?? "";
            if (pathParts.Count > 0)
            {
                psi.EnvironmentVariables["PATH"] = string.Join(";", pathParts) + ";" + existingPath;
            }
            if (string.IsNullOrWhiteSpace(psi.EnvironmentVariables["GLEW_ROOT"]))
            {
                psi.EnvironmentVariables["GLEW_ROOT"] = @"C:\Users\brand\miniconda3\Library";
            }
        }

        private static void AddPath(List<string> paths, string path)
        {
            if (string.IsNullOrWhiteSpace(path) || !Directory.Exists(path))
            {
                return;
            }
            if (!paths.Exists(p => p.Equals(path, StringComparison.OrdinalIgnoreCase)))
            {
                paths.Add(path);
            }
        }

        private static void WriteLaunchLog(string outputFolder,
                                           string workerExePath,
                                           ProcessStartInfo psi,
                                           int exitCode,
                                           string stdout,
                                           string stderr)
        {
            try
            {
                string logPath = Path.Combine(outputFolder, "worker_launch.log");
                File.WriteAllText(logPath,
                    "workerExePath=" + workerExePath + Environment.NewLine +
                    "workingDirectory=" + psi.WorkingDirectory + Environment.NewLine +
                    "arguments=" + psi.Arguments + Environment.NewLine +
                    "exitCode=" + exitCode + Environment.NewLine +
                    "exitCodeHex=0x" + exitCode.ToString("X8") + Environment.NewLine +
                    "path=" + (psi.EnvironmentVariables["PATH"] ?? "") + Environment.NewLine +
                    "glewRoot=" + (psi.EnvironmentVariables["GLEW_ROOT"] ?? "") + Environment.NewLine +
                    "stdout=" + Environment.NewLine + stdout + Environment.NewLine +
                    "stderr=" + Environment.NewLine + stderr + Environment.NewLine);
            }
            catch
            {
                // Launch diagnostics must never mask the original worker failure.
            }
        }

        private static WorkerResult ParseWorkerResult(string json)
        {
            var serializer = new JavaScriptSerializer();
            var data = serializer.Deserialize<Dictionary<string, object>>(json);
            var result = new WorkerResult
            {
                Success = GetBool(data, "success"),
                ErrorMessage = GetString(data, "errorMessage"),
                InputFolder = GetString(data, "inputFolder"),
                OutputFolder = GetString(data, "outputFolder"),
                StraightStepPath = GetString(data, "straightStepPath"),
                StraightReportPath = GetString(data, "straightReportPath"),
                CamSafeStep = GetBool(data, "camSafeStep"),
                CamSafeFaceCount = GetInt(data, "camSafeFaceCount"),
                CamSafeCylindricalSurfaceCount = GetInt(data, "camSafeCylindricalSurfaceCount"),
                NotchCount = GetInt(data, "notchCount")
            };

            if (data.TryGetValue("warnings", out object warningsObj) && warningsObj is IEnumerable warnings)
            {
                foreach (object warning in warnings)
                {
                    if (warning != null)
                    {
                        result.Warnings.Add(warning.ToString());
                    }
                }
            }
            return result;
        }

        private static string GetString(Dictionary<string, object> data, string key)
        {
            return data.TryGetValue(key, out object value) && value != null ? value.ToString() : "";
        }

        private static int GetInt(Dictionary<string, object> data, string key)
        {
            if (!data.TryGetValue(key, out object value) || value == null)
            {
                return 0;
            }
            return Convert.ToInt32(value);
        }

        private static bool GetBool(Dictionary<string, object> data, string key)
        {
            return data.TryGetValue(key, out object value) && value != null && Convert.ToBoolean(value);
        }
    }
}
