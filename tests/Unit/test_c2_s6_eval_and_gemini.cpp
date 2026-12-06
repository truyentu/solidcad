// tests/Unit/test_c2_s6_eval_and_gemini.cpp
// C2-S6 TDD Verification: Eval Suite v2 (20/20 Stage B-2/B-3/B-4 tasks, Pass@1 == 100%, Track B1 replay 20/20)
// + Python GeminiProvider loopback HTTP verification (x-goog-api-key, systemInstruction, 429/503 retry, Self-Measure, VerifierLoop == 10.0).
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>

#include <iostream>

namespace {

int g_failures = 0;

void check(bool cond, const char* msg)
{
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        ++g_failures;
    } else {
        std::cout << "[PASS] " << msg << "\n";
    }
}

QString findPythonExe()
{
    const QString envPy = qEnvironmentVariable("TUBECAD_PYTHON_EXECUTABLE").trimmed();
    if (!envPy.isEmpty() && QFileInfo::exists(envPy)) return envPy;

    const QString venvPy = QDir::home().filePath(
        QStringLiteral(".gemini/antigravity/plugin_data/brand-dev-kit/inspire-venv/Scripts/python.exe"));
    if (QFileInfo::exists(venvPy)) return venvPy;

    const QString bootPy = QStringLiteral(REPO_ROOT_DIR "/out/wasm-sdk/toolchain/bootstrap-python/python.exe");
    if (QFileInfo::exists(bootPy)) return bootPy;

    for (const QString& name : {QStringLiteral("python"), QStringLiteral("python3")}) {
        const QString p = QStandardPaths::findExecutable(name);
        if (!p.isEmpty() && !p.contains(QLatin1String("WindowsApps"), Qt::CaseInsensitive)) return p;
    }
    return {};
}

bool runPythonScript(const QString& pyExe, const QStringList& args, const QString& workerExe, int timeoutMs)
{
    QProcess proc;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const QString binDir = QFileInfo(workerExe).absolutePath();
    env.insert(QStringLiteral("PATH"), binDir + QDir::listSeparator() + env.value(QStringLiteral("PATH")));
    proc.setProcessEnvironment(env);
    proc.start(pyExe, args);
    if (!proc.waitForStarted(15000)) {
        std::cerr << "Failed to start python: " << pyExe.toStdString() << "\n";
        return false;
    }
    if (!proc.waitForFinished(timeoutMs)) {
        proc.kill();
        proc.waitForFinished(3000);
        std::cerr << "Python script timed out.\n";
        return false;
    }
    const QByteArray out = proc.readAllStandardOutput();
    const QByteArray err = proc.readAllStandardError();
    if (!out.isEmpty()) std::cout << out.constData() << "\n";
    if (!err.isEmpty()) std::cerr << err.constData() << "\n";
    return proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);

    const QString pyExe = findPythonExe();
    const QString workerExe = QStringLiteral(TUBECAD_WORKER_EXE);
    check(!pyExe.isEmpty() && QFileInfo::exists(pyExe), "C2-S6.1a: Found Python 3 runtime");
    check(QFileInfo::exists(workerExe), "C2-S6.1b: Found Release tubecad_worker.exe");
    if (pyExe.isEmpty() || !QFileInfo::exists(workerExe)) return 1;

    // 1. Run Python GeminiProvider loopback HTTP + Self-Measure + C++ VerifierLoop test
    const QString geminiTest = QStringLiteral(REPO_ROOT_DIR "/tools/tubecad-ai-sidecar/tests/test_gemini_loopback_v2.py");
    check(runPythonScript(pyExe, {geminiTest, QStringLiteral("--worker"), workerExe}, workerExe, 120000),
          "C2-S6.2: Python GeminiProvider loopback HTTP (x-goog-api-key, 429/503 retry, Self-Measure, reward=10.0)");

    // 2. Run 20-Case Eval Suite v2 + Track B1 Trace Replay verification
    const QString runnerV2 = QStringLiteral(REPO_ROOT_DIR "/tools/ai-eval/run_benchmark_v2.py");
    const QString reportPath = QStringLiteral(REPO_ROOT_DIR "/debug_output/ai_eval/latest_eval_v2_report.json");
    const bool evalOk = runPythonScript(
        pyExe,
        {runnerV2, QStringLiteral("--model"), QStringLiteral("mock-deterministic"),
         QStringLiteral("--worker"), workerExe,
         QStringLiteral("--output"), reportPath,
         QStringLiteral("--verify-replay")},
        workerExe,
        300000);
    check(evalOk, "C2-S6.3a: Eval Suite v2 (20 Stage B-2/B-3/B-4 tasks) exits 0 with Track B1 replay");

    QFile repFile(reportPath);
    check(repFile.open(QIODevice::ReadOnly), "C2-S6.3b: latest_eval_v2_report.json readable");
    if (repFile.isOpen()) {
        const QJsonObject rep = QJsonDocument::fromJson(repFile.readAll()).object();
        check(rep.value(QStringLiteral("totalTasks")).toInt() == 20, "C2-S6.3c: Eval v2 ran exactly 20 tasks");
        check(rep.value(QStringLiteral("passedTasks")).toInt() == 20, "C2-S6.3d: Eval v2 passed 20/20 tasks");
        check(rep.value(QStringLiteral("passAt1Tasks")).toInt() == 20, "C2-S6.3e: Eval v2 Pass@1 == 20/20 (100%)");
        check(rep.value(QStringLiteral("replayVerifiedTasks")).toInt() == 20, "C2-S6.3f: Eval v2 Track B1 replay == 20/20");
        check(rep.value(QStringLiteral("mcpToolsOk")).toBool(), "C2-S6.3g: Eval v2 MCP measure/BOM/ShopPack verified");
    }

    return g_failures == 0 ? 0 : 1;
}
