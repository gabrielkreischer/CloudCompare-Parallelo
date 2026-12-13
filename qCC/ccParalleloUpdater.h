#pragma once

// Parallelo: "Atualizar" button support.
// Checks the latest GitHub release of the Parallelo build, downloads it and replaces the
// installed files after CloudCompare closes (Windows only: uses the curl/tar bundled with Windows 10+).

class QWidget;

namespace ccParalleloUpdater
{
	//! Checks for a newer build and, if the user agrees, downloads and installs it (restarts the app)
	void checkAndUpdate(QWidget* parent);
} // namespace ccParalleloUpdater
