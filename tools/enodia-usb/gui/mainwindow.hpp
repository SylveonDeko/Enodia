/*
 * Copyright (C) 2026 SylveonDeko
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 *
 * This program is distributed in the hope it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#pragma once

#include <QMainWindow>
#include <QThread>
#include <atomic>
#include <memory>

#include "../hekate.hpp"

class QLabel;
class QLineEdit;
class QPushButton;
class QProgressBar;
class QCheckBox;
class QComboBox;
class QListWidget;
class QTimer;

class TransferJob : public QThread
{
	Q_OBJECT
public:
	enum Kind { Backup, Restore };

	TransferJob(HekateDevice &dev, Kind kind, QObject *parent = nullptr);
	void cancel() { cancel_ = true; }

	QString     base;
	QStringList files;
	uint64_t    lba = 0;
	uint64_t    sectors = 0;
	bool        split = false;
	bool        verify = false;

signals:
	void progress(QString stage, quint64 done, quint64 total);
	void finished(bool ok, QString error);

protected:
	void run() override;

private:
	HekateDevice &dev_;
	Kind kind_;
	std::atomic<bool> cancel_{false};
};

class MainWindow : public QMainWindow
{
	Q_OBJECT
public:
	explicit MainWindow(QWidget *parent = nullptr);

private slots:
	void poll();
	void sendText();
	void sendControl(HekateAction action);
	void startUms();
	void screenshot();
	void browseBackup();
	void startBackup();
	void browseRestore();
	void scanRestore();
	void startRestore();
	void cancelJob();
	void jobProgress(QString stage, quint64 done, quint64 total);
	void jobFinished(bool ok, QString error);

private:
	void setConnected(bool connected);
	void setBusy(bool busy);
	bool claim();
	QString imageName() const;
	QStringList findImages(const QString &dir) const;

	HekateDevice dev_;
	bool connected_ = false;
	HekateInfo info_{};
	QTimer *timer_;
	std::unique_ptr<TransferJob> job_;
	qint64 jobStartMs_ = 0;

	QLabel *status_;
	QLabel *details_;
	QLineEdit *text_;
	QPushButton *textBtn_;
	QPushButton *endBtn_;
	QPushButton *rebootBtn_;
	QPushButton *ofwBtn_;
	QPushButton *rcmBtn_;
	QPushButton *powerBtn_;
	QPushButton *shotBtn_;
	QComboBox *launchEntry_;
	QPushButton *launchBtn_;
	std::vector<HekateEntry> entries_;
	QComboBox *umsDisk_;
	QCheckBox *umsRo_;
	QPushButton *umsBtn_;

	QLineEdit *backupPath_;
	QCheckBox *backupSplit_;
	QCheckBox *backupVerify_;
	QPushButton *backupBtn_;

	QLineEdit *restorePath_;
	QListWidget *restoreFiles_;
	QCheckBox *restoreVerify_;
	QPushButton *restoreBtn_;

	QProgressBar *progress_;
	QLabel *progressText_;
	QPushButton *cancelBtn_;
};
