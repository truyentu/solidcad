#include <QCoreApplication>
#include <QProcess>

#include <cassert>
#include <cstdlib>
#include <iostream>

static int childCheck(const QString& value) {
#ifdef _MSC_VER
    // Console-only failure evidence: never open a CRT/WER dialog.
    _set_error_mode(_OUT_TO_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
    bool ok = false;
    const int expected = value.toInt(&ok);
    if (!ok) return 2;
    const int observed = 42;
    std::cerr << "observed=" << observed << " expected=" << expected << std::endl;
    assert(observed == expected);
    std::cout << "assert child OK" << std::endl;
    return 0;
}

static bool runChild(int expected, bool shouldPass) {
    QProcess child;
    child.start(QCoreApplication::applicationFilePath(),
                {QStringLiteral("--child"), QString::number(expected)});
    if (!child.waitForStarted(5000) || !child.waitForFinished(10000)) {
        std::cerr << "FAIL: child start/timeout: " << child.errorString().toStdString() << std::endl;
        child.kill();
        child.waitForFinished(1000);
        return false;
    }
    const QByteArray output = child.readAllStandardOutput();
    const QByteArray error = child.readAllStandardError();
    std::cout << "expected=" << expected << " exit=" << child.exitCode()
              << " crash=" << (child.exitStatus() == QProcess::CrashExit) << std::endl;
    std::cerr << error.constData();
    if (shouldPass) {
        return child.exitStatus() == QProcess::NormalExit && child.exitCode() == 0 &&
               output.contains("assert child OK");
    }
    return (child.exitStatus() == QProcess::CrashExit || child.exitCode() != 0) &&
           error.contains("observed == expected");
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    if (args.size() == 3 && args.at(1) == QStringLiteral("--child")) {
        return childCheck(args.at(2));
    }
    if (args.size() != 1) return 2;
    if (!runChild(42, true)) {
        std::cerr << "FAIL: correct expected value did not pass" << std::endl;
        return 1;
    }
    if (!runChild(43, false)) {
        std::cerr << "FAIL: incorrect expected value did not trigger standard assert" << std::endl;
        return 1;
    }
    std::cout << "test_release_assertions OK: correct passes, wrong expected asserts" << std::endl;
    return 0;
}
