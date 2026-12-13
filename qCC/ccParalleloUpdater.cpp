#include "ccParalleloUpdater.h"

// Qt
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QProcess>
#include <QStandardPaths>
#include <QTextStream>
#include <QWidget>

#ifndef PARALLELO_BUILD_NUMBER
#define PARALLELO_BUILD_NUMBER 0
#endif

namespace
{
	const char* RELEASE_API_URL = "https://api.github.com/repos/gabrielkreischer/CloudCompare-Parallelo/releases/tags/parallelo-latest";

	bool IsWritableFolder(const QString& folder)
	{
		QFile probe(QDir(folder).filePath(".parallelo_write_test"));
		if (!probe.open(QIODevice::WriteOnly))
		{
			return false;
		}
		probe.close();
		probe.remove();
		return true;
	}

	// Batch script run after CloudCompare closes: download, extract, copy over the install folder, restart
	QString BuildScript(const QString& appDir, const QString& exePath, const QString& url)
	{
		const QString native = QDir::toNativeSeparators(appDir);
		const QString exe    = QDir::toNativeSeparators(exePath);

		QString s;
		QTextStream out(&s);
		out << "@echo off\r\n"
		    << "chcp 65001 >nul\r\n"
		    << "title Atualizando CloudCompare Parallelo\r\n"
		    << "set \"APP=" << native << "\"\r\n"
		    << "set \"WORK=%TEMP%\\parallelo_update\"\r\n"
		    << "echo Baixando a nova versao... (nao feche esta janela)\r\n"
		    << "rmdir /s /q \"%WORK%\" 2>nul\r\n"
		    << "mkdir \"%WORK%\"\r\n"
		    << "curl.exe -L --fail -o \"%WORK%\\update.zip\" \"" << url << "\"\r\n"
		    << "if errorlevel 1 goto fail\r\n"
		    << "echo Aguardando o CloudCompare fechar...\r\n"
		    << "set /a N=0\r\n"
		    << ":wait\r\n"
		    << "tasklist /fi \"imagename eq CloudCompare.exe\" 2>nul | find /i \"CloudCompare.exe\" >nul\r\n"
		    << "if errorlevel 1 goto extract\r\n"
		    << "set /a N+=1\r\n"
		    << "if %N% gtr 600 goto fail\r\n"
		    << "timeout /t 1 /nobreak >nul\r\n"
		    << "goto wait\r\n"
		    << ":extract\r\n"
		    << "echo Instalando...\r\n"
		    << "mkdir \"%WORK%\\files\"\r\n"
		    << "tar.exe -xf \"%WORK%\\update.zip\" -C \"%WORK%\\files\"\r\n"
		    << "if errorlevel 1 goto fail\r\n"
		    << "xcopy \"%WORK%\\files\\*\" \"%APP%\\\" /e /y /q /i\r\n"
		    << "if errorlevel 1 goto fail\r\n"
		    << "rmdir /s /q \"%WORK%\" 2>nul\r\n"
		    << "start \"\" \"" << exe << "\"\r\n"
		    << "exit /b 0\r\n"
		    << ":fail\r\n"
		    << "echo.\r\n"
		    << "echo Falha ao atualizar. Nada foi perdido: abra o CloudCompare normalmente e tente de novo.\r\n"
		    << "pause\r\n"
		    << "start \"\" \"" << exe << "\"\r\n"
		    << "exit /b 1\r\n";
		return s;
	}
} // namespace

void ccParalleloUpdater::checkAndUpdate(QWidget* parent)
{
#ifndef Q_OS_WIN
	QMessageBox::information(parent, QStringLiteral("Atualizar Parallelo"), QStringLiteral("A atualização automática está disponível apenas no Windows."));
	return;
#else
	const QString title = QStringLiteral("Atualizar Parallelo");

	QApplication::setOverrideCursor(Qt::WaitCursor);
	QProcess curl;
	curl.start("curl.exe", {"-s", "-L", "--max-time", "20", "-H", "Accept: application/vnd.github+json", "-H", "User-Agent: CloudCompareParallelo", RELEASE_API_URL});
	const bool finished = curl.waitForFinished(30000);
	QApplication::restoreOverrideCursor();

	if (!finished || curl.exitCode() != 0)
	{
		QMessageBox::warning(parent, title, QStringLiteral("Não foi possível consultar a versão mais recente. Verifique a conexão com a internet."));
		return;
	}

	const QJsonObject release = QJsonDocument::fromJson(curl.readAllStandardOutput()).object();
	if (release.isEmpty() || !release.contains("assets"))
	{
		QMessageBox::warning(parent, title, QStringLiteral("Ainda não há uma versão publicada para atualizar."));
		return;
	}

	// release name is "Build <number>"
	const int latest = release.value("name").toString().section(' ', 1).toInt();
	const int current = PARALLELO_BUILD_NUMBER;

	QString url;
	for (const QJsonValue& v : release.value("assets").toArray())
	{
		const QJsonObject asset = v.toObject();
		if (asset.value("name").toString().endsWith(".zip"))
		{
			url = asset.value("browser_download_url").toString();
			break;
		}
	}

	if (url.isEmpty() || latest <= 0)
	{
		QMessageBox::warning(parent, title, QStringLiteral("A versão publicada não tem um pacote para baixar."));
		return;
	}

	if (latest <= current)
	{
		QMessageBox::information(parent, title, QStringLiteral("Você já está na versão mais recente (build %1).").arg(current));
		return;
	}

	const QString appDir = QCoreApplication::applicationDirPath();
	if (!IsWritableFolder(appDir))
	{
		QMessageBox::warning(parent,
		                     title,
		                     QStringLiteral("Não tenho permissão para gravar na pasta do programa:\n%1\n\n"
		                                    "Instale o CloudCompare Parallelo em uma pasta sem restrição (por exemplo C:\\CloudCompare-Parallelo) e tente de novo.")
		                         .arg(QDir::toNativeSeparators(appDir)));
		return;
	}

	if (QMessageBox::question(parent,
	                          title,
	                          QStringLiteral("Há uma versão nova (build %1; a sua é a %2).\n\n"
	                                         "O CloudCompare vai fechar, baixar a atualização e abrir de novo sozinho. "
	                                         "Salve seu trabalho antes. Continuar?")
	                              .arg(latest)
	                              .arg(current))
	    != QMessageBox::Yes)
	{
		return;
	}

	const QString scriptPath = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation)).filePath("parallelo_update.bat");
	QFile         script(scriptPath);
	if (!script.open(QIODevice::WriteOnly | QIODevice::Truncate))
	{
		QMessageBox::warning(parent, title, QStringLiteral("Não consegui criar o script de atualização."));
		return;
	}
	script.write(BuildScript(appDir, QCoreApplication::applicationFilePath(), url).toUtf8());
	script.close();

	if (!QProcess::startDetached("cmd.exe", {"/c", "start", "\"Atualizando\"", "cmd.exe", "/c", QDir::toNativeSeparators(scriptPath)}))
	{
		QMessageBox::warning(parent, title, QStringLiteral("Não consegui iniciar a atualização."));
		return;
	}

	// close the application (the script waits for it to exit)
	if (parent)
	{
		parent->close();
	}
	else
	{
		QCoreApplication::quit();
	}
#endif
}
