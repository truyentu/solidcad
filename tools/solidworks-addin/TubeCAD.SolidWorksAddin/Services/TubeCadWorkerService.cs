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
        public WorkerResult Run(string workerExePath, string inputFolder, string outputFolder)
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
            var psi = new ProcessStartInfo
            {
                FileName = workerExePath,
                Arguments = $"--input \"{inputFolder}\" --output \"{outputFolder}\" --mode solidworks-payload-straight --write-step --write-report",
                UseShellExecute = false,
                CreateNoWindow = true,
                RedirectStandardOutput = true,
                RedirectStandardError = true
            };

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
