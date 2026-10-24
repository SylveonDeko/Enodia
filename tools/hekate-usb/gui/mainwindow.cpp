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

#include "mainwindow.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

TransferJob::TransferJob(HekateDevice &dev, Kind kind, QObject *parent)
	: QThread(parent), dev_(dev), kind_(kind)
{
}

void TransferJob::run()
{
	auto cb = [this](const std::string &stage, uint64_t done, uint64_t total) {
		emit progress(QString::fromStdString(stage), done, total);
		return !cancel_.load();
	};

	if (!dev_.open())
	{
		emit finished(false, QString::fromStdString(dev_.lastError()));
		return;
	}

	bool ok;
	if (kind_ == Backup)
		ok = dev_.backup(base.toStdString(), lba, sectors, split, verify, cb);
	else
	{
		std::vector<std::string> f;
		for (const auto &s : files)
			f.push_back(s.toStdString());
		ok = dev_.restore(f, lba, verify, cb);
	}
	QString err = QString::fromStdString(dev_.lastError());
	dev_.close();
	emit finished(ok, err);
}

MainWindow::MainWindow(QWidget *parent)
	: QMainWindow(parent)
{
	setWindowTitle("hekate USB");
	auto *central = new QWidget(this);
	auto *root = new QVBoxLayout(central);

	auto *devBox = new QGroupBox("Device", central);
	auto *devLay = new QVBoxLayout(devBox);
	status_ = new QLabel("No device", devBox);
	details_ = new QLabel("", devBox);
	details_->setTextFormat(Qt::PlainText);
	devLay->addWidget(status_);
	devLay->addWidget(details_);
	root->addWidget(devBox);

	auto *ctrlBox = new QGroupBox("Control", central);
	auto *ctrlLay = new QVBoxLayout(ctrlBox);
	auto *textRow = new QHBoxLayout();
	text_ = new QLineEdit(ctrlBox);
	text_->setPlaceholderText("Text to show on the Switch");
	textBtn_ = new QPushButton("Show", ctrlBox);
	textRow->addWidget(text_);
	textRow->addWidget(textBtn_);
	ctrlLay->addLayout(textRow);
	auto *btnRow = new QHBoxLayout();
	endBtn_ = new QPushButton("End UMS", ctrlBox);
	rebootBtn_ = new QPushButton("Reboot", ctrlBox);
	ofwBtn_ = new QPushButton("Reboot to OFW", ctrlBox);
	rcmBtn_ = new QPushButton("Reboot to RCM", ctrlBox);
	powerBtn_ = new QPushButton("Power off", ctrlBox);
	shotBtn_ = new QPushButton("Screenshot", ctrlBox);
	btnRow->addWidget(endBtn_);
	btnRow->addWidget(rebootBtn_);
	btnRow->addWidget(ofwBtn_);
	btnRow->addWidget(rcmBtn_);
	btnRow->addWidget(powerBtn_);
	btnRow->addWidget(shotBtn_);
	ctrlLay->addLayout(btnRow);
	auto *launchRow = new QHBoxLayout();
	launchRow->addWidget(new QLabel("Boot entry", ctrlBox));
	launchEntry_ = new QComboBox(ctrlBox);
	launchEntry_->setSizeAdjustPolicy(QComboBox::AdjustToContents);
	launchBtn_ = new QPushButton("Launch", ctrlBox);
	launchRow->addWidget(launchEntry_, 1);
	launchRow->addWidget(launchBtn_);
	ctrlLay->addLayout(launchRow);
	auto *umsRow = new QHBoxLayout();
	umsRow->addWidget(new QLabel("UMS disk", ctrlBox));
	umsDisk_ = new QComboBox(ctrlBox);
	umsDisk_->addItems({ "SD card", "eMMC BOOT0", "eMMC BOOT1", "eMMC GPP", "emuMMC BOOT0", "emuMMC BOOT1", "emuMMC GPP" });
	umsRo_ = new QCheckBox("Read only", ctrlBox);
	connect(umsDisk_, &QComboBox::currentIndexChanged, this, [this](int i) { umsRo_->setChecked(i != 0); });
	umsBtn_ = new QPushButton("Start UMS", ctrlBox);
	umsRow->addWidget(umsDisk_, 1);
	umsRow->addWidget(umsRo_);
	umsRow->addWidget(umsBtn_);
	ctrlLay->addLayout(umsRow);
	root->addWidget(ctrlBox);

	auto *backupBox = new QGroupBox("Backup", central);
	auto *backupLay = new QVBoxLayout(backupBox);
	auto *backupRow = new QHBoxLayout();
	backupPath_ = new QLineEdit(backupBox);
	backupPath_->setPlaceholderText("Backup folder");
	auto *browse = new QPushButton("Browse", backupBox);
	backupRow->addWidget(backupPath_);
	backupRow->addWidget(browse);
	backupLay->addLayout(backupRow);
	auto *backupOpts = new QHBoxLayout();
	backupSplit_ = new QCheckBox("Split into 2 GB parts", backupBox);
	backupSplit_->setChecked(true);
	backupVerify_ = new QCheckBox("Verify on device", backupBox);
	backupVerify_->setChecked(true);
	backupBtn_ = new QPushButton("Start backup", backupBox);
	backupOpts->addWidget(backupSplit_);
	backupOpts->addWidget(backupVerify_);
	backupOpts->addStretch();
	backupOpts->addWidget(backupBtn_);
	backupLay->addLayout(backupOpts);
	root->addWidget(backupBox);

	auto *restoreBox = new QGroupBox("Restore", central);
	auto *restoreLay = new QVBoxLayout(restoreBox);
	auto *restoreRow = new QHBoxLayout();
	restorePath_ = new QLineEdit(restoreBox);
	restorePath_->setPlaceholderText("Backup folder");
	auto *restoreBrowse = new QPushButton("Browse", restoreBox);
	restoreRow->addWidget(restorePath_);
	restoreRow->addWidget(restoreBrowse);
	restoreLay->addLayout(restoreRow);
	restoreFiles_ = new QListWidget(restoreBox);
	restoreFiles_->setMaximumHeight(90);
	restoreFiles_->setSelectionMode(QAbstractItemView::NoSelection);
	restoreLay->addWidget(restoreFiles_);
	auto *restoreOpts = new QHBoxLayout();
	restoreVerify_ = new QCheckBox("Verify on device", restoreBox);
	restoreVerify_->setChecked(true);
	restoreBtn_ = new QPushButton("Start restore", restoreBox);
	restoreOpts->addWidget(restoreVerify_);
	restoreOpts->addStretch();
	restoreOpts->addWidget(restoreBtn_);
	restoreLay->addLayout(restoreOpts);
	root->addWidget(restoreBox);

	auto *progRow = new QHBoxLayout();
	progress_ = new QProgressBar(central);
	progress_->setRange(0, 1000);
	progressText_ = new QLabel("", central);
	cancelBtn_ = new QPushButton("Cancel", central);
	cancelBtn_->setEnabled(false);
	progRow->addWidget(progress_, 1);
	progRow->addWidget(progressText_);
	progRow->addWidget(cancelBtn_);
	root->addLayout(progRow);

	setCentralWidget(central);
	resize(720, 680);

	connect(textBtn_, &QPushButton::clicked, this, &MainWindow::sendText);
	connect(endBtn_, &QPushButton::clicked, this, [this] { sendControl(HekateAction::End); });
	connect(rebootBtn_, &QPushButton::clicked, this, [this] { sendControl(HekateAction::Reboot); });
	connect(ofwBtn_, &QPushButton::clicked, this, [this] { sendControl(HekateAction::RebootOfw); });
	connect(rcmBtn_, &QPushButton::clicked, this, [this] { sendControl(HekateAction::RebootRcm); });
	connect(powerBtn_, &QPushButton::clicked, this, [this] { sendControl(HekateAction::PowerOff); });
	connect(launchBtn_, &QPushButton::clicked, this, [this] {
		int i = launchEntry_->currentIndex();
		if (i < 0 || i >= (int)entries_.size())
			return;
		sendControl(entries_[(size_t)i].moreCfg ? HekateAction::LaunchMoreCfg : HekateAction::Launch);
	});
	connect(umsBtn_, &QPushButton::clicked, this, &MainWindow::startUms);
	connect(shotBtn_, &QPushButton::clicked, this, &MainWindow::screenshot);
	connect(browse, &QPushButton::clicked, this, &MainWindow::browseBackup);
	connect(backupBtn_, &QPushButton::clicked, this, &MainWindow::startBackup);
	connect(restoreBrowse, &QPushButton::clicked, this, &MainWindow::browseRestore);
	connect(restorePath_, &QLineEdit::textChanged, this, &MainWindow::scanRestore);
	connect(restoreBtn_, &QPushButton::clicked, this, &MainWindow::startRestore);
	connect(cancelBtn_, &QPushButton::clicked, this, &MainWindow::cancelJob);

	timer_ = new QTimer(this);
	connect(timer_, &QTimer::timeout, this, &MainWindow::poll);
	timer_->start(1500);
	setConnected(false);
	poll();
}

void MainWindow::setConnected(bool connected)
{
	connected_ = connected;
	bool disk = connected && info_.lunType != kHekateLunNone;
	for (QWidget *w : std::initializer_list<QWidget *>{ rebootBtn_, ofwBtn_, rcmBtn_, powerBtn_, shotBtn_, launchBtn_, umsBtn_ })
		w->setEnabled(connected && !job_);
	for (QWidget *w : std::initializer_list<QWidget *>{ textBtn_, endBtn_, backupBtn_, restoreBtn_ })
		w->setEnabled(disk && !job_);
	if (!connected)
	{
		status_->setText("No device");
		details_->setText("Start a UMS from USB Tools in Nyx, or turn on USB Control in Nyx options.");
	}
}

void MainWindow::setBusy(bool busy)
{
	cancelBtn_->setEnabled(busy);
	for (QWidget *w : std::initializer_list<QWidget *>{ textBtn_, endBtn_, rebootBtn_, ofwBtn_, rcmBtn_, powerBtn_, shotBtn_, launchBtn_, umsBtn_, backupBtn_, restoreBtn_ })
		w->setEnabled(connected_ && !busy);
	if (busy)
		timer_->stop();
	else
		timer_->start(1500);
}

void MainWindow::poll()
{
	if (job_)
		return;

	if (!HekateDevice::present())
	{
		if (connected_)
			setConnected(false);
		return;
	}
	if (connected_)
		return;

	if (HekateDevice::presentUms())
	{
		info_ = {};
		entries_.clear();
		status_->setText("Nyx UMS is active");
		details_->setText("The disk belongs to the OS while it is mounted.\nUnmount it in your file manager to back up, restore or end UMS from here.");
		setConnected(true);
		launchEntry_->clear();
		launchBtn_->setEnabled(false);
		return;
	}

	if (!dev_.open())
		return;
	info_ = dev_.info();
	QString where = QString::fromStdString(dev_.path());
	entries_.clear();
	dev_.entries(entries_);
	dev_.close();

	if (info_.lunType == kHekateLunNone)
	{
		status_->setText(QString("Connected to Nyx on %1").arg(where));
		details_->setText(QString("Nyx %1  %2\nIdle. Start UMS to back up or restore.")
			.arg(QString::fromStdString(info_.nyxVersion()), info_.soc ? "T210B01" : "T210"));
	}
	else
	{
		status_->setText(QString("Connected to %1 on %2").arg(QString::fromStdString(info_.lunName()), where));
		details_->setText(QString("Nyx %1  %2\n%3: %4 MB, %5\nSD %6 MB, eMMC %7 MB, serial %8")
			.arg(QString::fromStdString(info_.nyxVersion()), info_.soc ? "T210B01" : "T210",
				 QString::fromStdString(info_.lunName()), QString::number(info_.lunSectors / 2048ull), info_.lunRo ? "read only" : "read write",
				 QString::number(info_.sdSectors / 2048ull), QString::number(info_.emmcSectors / 2048ull),
				 QString::number(info_.emmcSerial, 16).toUpper()));
	}

	setConnected(true);
	scanRestore();
	launchEntry_->clear();
	for (const auto &e : entries_)
		launchEntry_->addItem(QString::fromStdString(e.name) + (e.moreCfg ? "  (ini)" : ""));
	launchBtn_->setEnabled(!entries_.empty());
	rcmBtn_->setVisible(!info_.soc);
}

bool MainWindow::claim()
{
	if (dev_.open())
		return true;
	QMessageBox::warning(this, "hekate USB", QString::fromStdString(dev_.lastError()));
	return false;
}

void MainWindow::sendText()
{
	if (!claim())
		return;
	if (!dev_.setText(text_->text().toStdString()))
		QMessageBox::warning(this, "hekate USB", QString::fromStdString(dev_.lastError()));
	dev_.close();
}

void MainWindow::sendControl(HekateAction a)
{
	uint8_t arg = 0;
	if (a == HekateAction::Launch || a == HekateAction::LaunchMoreCfg)
		arg = (uint8_t)entries_[(size_t)launchEntry_->currentIndex()].index;
	if (!claim())
		return;
	bool ok = dev_.control(a, arg);
	QString err = QString::fromStdString(dev_.lastError());
	dev_.close();
	if (!ok)
	{
		QMessageBox::warning(this, "hekate USB", err);
		return;
	}
	setConnected(false);
}

void MainWindow::screenshot()
{
	if (!claim())
		return;
	std::vector<uint8_t> px;
	bool ok = dev_.screenshot(px);
	QString err = QString::fromStdString(dev_.lastError());
	dev_.close();
	if (!ok)
	{
		QMessageBox::warning(this, "hekate USB", err);
		return;
	}
	QString name = "nyx" + QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss") + ".png";
	QString file = QFileDialog::getSaveFileName(this, "Save screenshot", QDir(backupPath_->text()).filePath(name), "Images (*.png *.bmp)");
	if (file.isEmpty())
		return;
	QImage img(px.data(), (int)HekateDevice::kScreenW, (int)HekateDevice::kScreenH, QImage::Format_RGB32);
	if (!img.save(file))
		QMessageBox::warning(this, "hekate USB", "Cannot write " + file);
}

void MainWindow::startUms()
{
	if (!claim())
		return;
	bool ok = dev_.startUms((HekateUms)umsDisk_->currentIndex(), umsRo_->isChecked());
	QString err = QString::fromStdString(dev_.lastError());
	dev_.close();
	if (!ok)
	{
		QMessageBox::warning(this, "hekate USB", err);
		return;
	}
	setConnected(false);
}

QString MainWindow::imageName() const
{
	if (info_.lunType == 0)
		return "sd.bin";
	switch (info_.lunPartition)
	{
	case 1: return "rawnand.bin";
	case 2: return "BOOT0";
	case 3: return "BOOT1";
	}
	return "emmc_raw.bin";
}

QStringList MainWindow::findImages(const QString &dir) const
{
	QString name = imageName();
	QDir d(dir);
	QStringList out;
	if (d.exists(name))
		out << d.filePath(name);
	QStringList parts = d.entryList({name + ".*"}, QDir::Files, QDir::Name);
	for (const auto &p : parts)
		if (!p.endsWith(".sha256"))
			out << d.filePath(p);
	return out;
}

void MainWindow::browseBackup()
{
	QString dir = QFileDialog::getExistingDirectory(this, "Backup folder", backupPath_->text());
	if (!dir.isEmpty())
		backupPath_->setText(dir);
}

void MainWindow::startBackup()
{
	if (backupPath_->text().isEmpty())
	{
		browseBackup();
		if (backupPath_->text().isEmpty())
			return;
	}
	QDir dir(backupPath_->text());
	if (!dir.exists() && !dir.mkpath("."))
	{
		QMessageBox::warning(this, "hekate USB", "Cannot create the backup folder");
		return;
	}
	bool gpp = info_.lunType != 0 && info_.lunPartition == 1;
	job_ = std::make_unique<TransferJob>(dev_, TransferJob::Backup);
	job_->base = dir.filePath(imageName());
	job_->split = gpp && backupSplit_->isChecked();
	job_->verify = backupVerify_->isChecked();
	connect(job_.get(), &TransferJob::progress, this, &MainWindow::jobProgress);
	connect(job_.get(), &TransferJob::finished, this, &MainWindow::jobFinished);
	jobStartMs_ = QDateTime::currentMSecsSinceEpoch();
	setBusy(true);
	job_->start();
}

void MainWindow::browseRestore()
{
	QString dir = QFileDialog::getExistingDirectory(this, "Backup folder", restorePath_->text());
	if (!dir.isEmpty())
		restorePath_->setText(dir);
}

void MainWindow::scanRestore()
{
	restoreFiles_->clear();
	if (!connected_ || restorePath_->text().isEmpty())
		return;
	for (const auto &f : findImages(restorePath_->text()))
		restoreFiles_->addItem(f);
	if (!restoreFiles_->count())
		restoreFiles_->addItem("No " + imageName() + " in this folder");
}

void MainWindow::startRestore()
{
	QStringList files = findImages(restorePath_->text());
	if (files.isEmpty())
	{
		browseRestore();
		files = findImages(restorePath_->text());
		if (files.isEmpty())
			return;
	}
	if (QMessageBox::question(this, "hekate USB", QString("Write %1 file(s) to %2 starting at sector 0?")
			.arg(files.count()).arg(QString::fromStdString(info_.lunName()))) != QMessageBox::Yes)
		return;

	job_ = std::make_unique<TransferJob>(dev_, TransferJob::Restore);
	job_->files = files;
	job_->verify = restoreVerify_->isChecked();
	connect(job_.get(), &TransferJob::progress, this, &MainWindow::jobProgress);
	connect(job_.get(), &TransferJob::finished, this, &MainWindow::jobFinished);
	jobStartMs_ = QDateTime::currentMSecsSinceEpoch();
	setBusy(true);
	job_->start();
}

void MainWindow::cancelJob()
{
	if (job_)
		job_->cancel();
}

void MainWindow::jobProgress(QString stage, quint64 done, quint64 total)
{
	double s = (double)(QDateTime::currentMSecsSinceEpoch() - jobStartMs_) / 1000.0;
	double rate = s > 0 ? (double)done / s / 1e6 : 0;
	progress_->setValue(total ? (int)(done * 1000 / total) : 0);
	progressText_->setText(QString("%1  %2 / %3 MB  %4 MB/s").arg(stage).arg(done >> 20).arg(total >> 20).arg(rate, 0, 'f', 1));
}

void MainWindow::jobFinished(bool ok, QString error)
{
	job_->wait();
	job_.reset();
	setBusy(false);
	if (ok)
	{
		progress_->setValue(1000);
		progressText_->setText("Done");
	}
	else
	{
		progressText_->setText(error);
		QMessageBox::warning(this, "hekate USB", error);
	}
}
