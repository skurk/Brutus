#include <QDebug>
#include <QApplication>
#include <QBuffer>
#include <QCloseEvent>
#include <QJsonArray>
#include <QAudioDevice>
#include <QAudioSink>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFormLayout>
#include <QHeaderView>
#include <QImage>
#include <QIODevice>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMediaDevices>
#include <QMessageBox>
#include <QPainter>
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
#include <QPermissions>
#endif
#include <QPushButton>
#include <QGroupBox>
#include <QSettings>
#include <QSpinBox>
#include <QSplitter>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTabBar>
#include <QPainter>
#include <QTableWidget>
#include <QTimer>
#include <QHBoxLayout>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <deque>
#include <future>
#include <map>
#include <numbers>
#include <random>
#include <string_view>
#include <vector>
#include <unordered_map>
#include <unordered_set>

#include "Exchange.h"
#include "SimulationStatus.h"
#include "OnAir.h"
#include "ADIF.h"
#include <QFileDialog>
#include <QMenu>
#include <set>
#include "AudioInput.h"
#include "RigControl.h"
#include "RigDaemon.h"
#include "Transmitter.h"
#include "Simulator.h"
#include "MainWindow.h"
#include "Waterfall.h"
#include "Monitor.h"
#include "Misc.h"
#include "ModemSettings.h"

namespace Brutus
{
	namespace
	{
		// Owner-drawn tabs: 112x30, white when selected with a blue top accent, grey otherwise.
		class BrutusTabBar : public QTabBar
		{
			public:
				QSize tabSizeHint(int) const override
				{
					return {112, 30};
				}

			protected:
				void paintEvent(QPaintEvent *) override
				{
					QPainter painter(this);
					for (int i = 0; i < count(); ++i)
					{
						const bool selected = i == currentIndex();
						const QRect rect = tabRect(i);
						painter.fillRect(rect, selected ? QColor(255, 255, 255) : QColor(222, 228, 235));
						painter.setPen(QPen(QColor(150, 160, 172), 1));
						painter.drawRect(rect.adjusted(0, 0, -1, -1));
						if (selected)
						{
							painter.fillRect(QRect(rect.left(), rect.top(), rect.width(), 3), QColor(0, 120, 212));
						}
						painter.setPen(selected ? QColor(0, 0, 0) : QColor(70, 78, 90));
						painter.drawText(rect, Qt::AlignCenter, tabText(i));
					}
				}
		};

		class BrutusTabs : public QTabWidget
		{
			public:
				BrutusTabs()
				{
					setTabBar(new BrutusTabBar);
				}
		};

		// Same rules as the .NET station: empty, or four or six characters with a valid square (and subsquare).
		bool validLocator(const QString &grid)
		{
			if (grid.isEmpty())
			{
				return true;
			}
			if (grid.size() != 4 && grid.size() != 6)
			{
				return false;
			}
			const bool square = grid[0] >= 'A' && grid[0] <= 'R' && grid[1] >= 'A' && grid[1] <= 'R' && grid[2].isDigit() && grid[3].isDigit();
			return square && (grid.size() == 4 || (grid[4] >= 'A' && grid[4] <= 'X' && grid[5] >= 'A' && grid[5] <= 'X'));
		}
	}
	namespace
	{
		QJsonObject remoteOptions(const QComboBox *box)
		{
			QJsonArray options;
			for (int i = 0; i < box->count(); ++i)
			{
				options.append(box->itemText(i));
			}
			QJsonObject object;
			object.insert(QStringLiteral("options"), options);
			object.insert(QStringLiteral("selected"), box->currentIndex());
			object.insert(QStringLiteral("enabled"), box->isEnabled());
			return object;
		}

		QJsonObject remoteTable(const QTableWidget *table, bool queueable)
		{
			QJsonArray columns;
			for (int c = 0; c < table->columnCount(); ++c)
			{
				if (!table->isColumnHidden(c))
				{
					columns.append(table->model()->headerData(c, Qt::Horizontal).toString());
				}
			}

			QJsonArray rows;
			for (int r = 0; r < table->rowCount(); ++r)
			{
				QJsonArray cells;
				for (int c = 0; c < table->columnCount(); ++c)
				{
					if (!table->isColumnHidden(c))
					{
						const auto *item = table->item(r, c);
						cells.append(item ? item->text() : QString());
					}
				}

				const auto *first = table->item(r, 0);
				QJsonValue key;
				if (queueable && first && first->data(Qt::UserRole).toUInt() != 0)
				{
					key = first->text();
				}
				QJsonValue background;
				if (first && first->background().style() != Qt::NoBrush)
				{
					background = first->background().color().name();
				}

				QJsonObject row;
				row.insert(QStringLiteral("key"), key);
				row.insert(QStringLiteral("cells"), cells);
				row.insert(QStringLiteral("background"), background);
				rows.append(row);
			}

			QJsonObject object;
			object.insert(QStringLiteral("columns"), columns);
			object.insert(QStringLiteral("rows"), rows);
			return object;
		}
	}

	void MainWindow::setupTable(QTableWidget* table,QStringList labels)
	{
		table->setColumnCount(int(labels.size()));
		table->setHorizontalHeaderLabels(labels);
		table->setSelectionBehavior(QAbstractItemView::SelectRows);
		table->setEditTriggers(QAbstractItemView::NoEditTriggers);
		table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
		table->verticalHeader()->setVisible(false);
	}

	void MainWindow::spin(QFormLayout* layout, const QString &name, QSpinBox *box, int lo, int hi, int value)
	{
		box->setRange(lo,hi);
		box->setValue(value);
		layout->addRow(name,box);
	}

	void MainWindow::line(QTableWidget *t, const QStringList &values)
	{
		if (t->rowCount() >= 500)
		{
			t->removeRow(0);
		}

		const int row = t->rowCount();
		t->insertRow(row);

		for (int i=0; i<values.size(); ++i)
		{
			t->setItem(row, i, new QTableWidgetItem(values[i]));
		}

		t->scrollToBottom();
	}

	void MainWindow::updateMonitor()
	{
		playback_.stop();
		monitorRunning_ = false;
		reserve_.clear();
	}

	WorkPreference MainWindow::callerPreference()
	{
		return std::array{WorkPreference::weak,WorkPreference::strong,WorkPreference::strong,WorkPreference::random}.at(preferred_->currentIndex());
	}

	std::optional<SimulationSettings> MainWindow::sessionSettings()
	{
		const auto call = callsign_->text().trimmed().toUpper();

		if (!validCallsign(call.toStdString()) ||
			call.size()<3 ||
			!std::any_of(call.begin(),call.end(),[](QChar c) { return c.isDigit(); }) ||
			!std::any_of(call.begin(),call.end(),[](QChar c) { return c.isLetter();}))
		{
			status_->setText("Enter a callsign (up to 19 characters).");
			return {};
		}

		const auto grid = locator_->text().trimmed().toUpper();
		if (useLocators_->isChecked() && grid.isEmpty())
		{
			status_->setText("Enter your Maidenhead locator to use locators in the exchange.");
			return {};
		}
		if (!validLocator(grid))
		{
			status_->setText("Enter a Maidenhead locator with 4 or 6 characters (for example JO59 or JO59ab), or leave it empty.");
			return {};
		}
		settings_.setValue("callsign",call);
		settings_.setValue("locator",grid);
		settings_.setValue("useLocators",useLocators_->isChecked());
		settings_.setValue("simulatedNoise",simulatedNoise_->isChecked());
		settings_.setValue("speed",profile_->currentIndex());
		settings_.setValue("invitationSeconds",invitationSeconds_->value());

		return SimulationSettings
		{
			call.toStdString(),
			speeds.at(profile_->currentIndex()),
			callers_->value(),
			qrm_->value(),
			qrn_->value(),
			qsb_->value(),
			band_->value(),
			queueSize_->value(),
			retries_->value(),
			role_->currentIndex()==1,
			simultaneous_->isChecked(),
			workDupes_->isChecked(),
			callerPreference(),
			invitationSeconds_->value(),
			useLocators_->isChecked(),
			grid.toStdString(),
			simulatedNoise_->isChecked()
		};
	}


	QString MainWindow::logPath()
	{
		return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).filePath("brutus-demo.adi");
	}

	bool MainWindow::flushLog()
	{
		while (!logPending_.empty())
		{
			const auto path = logPath();
			logError_ = appendADIF(path,logPending_.front());

			if (!logError_.isEmpty())
			{
				status_->setText(QString("ADIF write failed (%1). Restart to retry: %2").arg(path,logError_));
				return false;
			}
			appendLogRow(logPending_.front());
			logPending_.pop_front();
		}
		return true;
	}

	void MainWindow::appendLogRow(const ADIFContact &contact)
	{
		logContacts_.push_back(contact);
		const auto report = [](std::optional<int> db) -> QString
		{
			if (!db)
			{
				return {};
			}
			if (*db == 0)
			{
				return QStringLiteral("00");
			}
			return QString("%1%2").arg(*db > 0 ? QChar('+') : QChar('-')).arg(qAbs(*db), 2, 10, QChar('0'));
		};

		const QStringList values
		{
			contact.started.toUTC().toString("yyyy-MM-dd HH:mm:ss"),
			contact.station,
			QString::number(contact.dialHz / 1e6, 'f', 6),
			report(contact.sent),
			report(contact.received),
			contact.ownCall,
			contact.simulated ? "Brutus BPSK (simulated)" : "Brutus BPSK"
		};

		log_->insertRow(0);
		for (int c = 0; c < values.size(); ++c)
		{
			log_->setItem(0, c, new QTableWidgetItem(values[c]));
		}

		if (tabs_ && tabs_->currentWidget() == logPage_)
		{
			status_->setText(QString("QSOs in log: %1").arg(log_->rowCount()));
		}
	}

	void MainWindow::loadLogRows()
	{
		for (const auto &contact : readADIF(logPath()))
		{
			appendLogRow(contact);
		}
	}

	void MainWindow::reloadLog()
	{
		logContacts_.clear();
		log_->setRowCount(0);
		loadLogRows();
	}

	// Rows are newest first, so row r maps to the contact at the same position counted from the end.
	std::set<int> MainWindow::selectedLogIndexes() const
	{
		std::set<int> indexes;
		for (const auto &index : log_->selectionModel()->selectedRows())
		{
			indexes.insert(int(logContacts_.size()) - 1 - index.row());
		}
		return indexes;
	}

	void MainWindow::exportAllLog()
	{
		const auto path = QFileDialog::getSaveFileName(this, "Export all QSOs", "brutus-log.adi", "ADIF log (*.adi);;All files (*)");
		if (path.isEmpty())
		{
			return;
		}
		const auto error = copyADIF(logPath(), path);
		status_->setText(error.isEmpty()
			? QString("Exported %1 QSO(s) to %2.").arg(int(logContacts_.size())).arg(path)
			: QString("Export failed. %1").arg(error));
	}

	void MainWindow::exportSelectedLog()
	{
		const auto indexes = selectedLogIndexes();
		if (indexes.empty())
		{
			return;
		}
		std::vector<ADIFContact> selected;
		for (const int index : indexes)
		{
			selected.push_back(logContacts_[index]);
		}
		const auto path = QFileDialog::getSaveFileName(this, "Export selected QSOs", "brutus-log.adi", "ADIF log (*.adi);;All files (*)");
		if (path.isEmpty())
		{
			return;
		}
		const auto error = writeADIFContacts(path, selected);
		status_->setText(error.isEmpty()
			? QString("Exported %1 QSO(s) to %2.").arg(int(selected.size())).arg(path)
			: QString("Export failed. %1").arg(error));
	}

	void MainWindow::clearLog()
	{
		if (QMessageBox::question(this, "Clear log", "Are you sure you want to remove all log entries?",
			QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
		{
			return;
		}
		const auto error = clearADIF(logPath());
		if (!error.isEmpty())
		{
			status_->setText(QString("Clear failed. %1").arg(error));
			return;
		}
		reloadLog();
		status_->setText("Log cleared.");
	}

	void MainWindow::deleteSelectedQsos()
	{
		const auto indexes = selectedLogIndexes();
		if (indexes.empty())
		{
			return;
		}
		const auto error = removeADIF(logPath(), indexes);
		if (!error.isEmpty())
		{
			status_->setText(QString("Delete failed. %1").arg(error));
			return;
		}
		reloadLog();
		status_->setText(QString("Deleted %1 QSO(s).").arg(int(indexes.size())));
	}

	void MainWindow::showLogMenu(const QPoint &pos)
	{
		const auto index = log_->indexAt(pos);
		if (!index.isValid())
		{
			return;
		}
		if (!log_->selectionModel()->isRowSelected(index.row(), QModelIndex()))
		{
			log_->selectRow(index.row());
		}
		const bool several = log_->selectionModel()->selectedRows().size() > 1;
		QMenu menu(this);
		QAction *remove = menu.addAction(several ? "Delete QSOs" : "Delete QSO");
		if (menu.exec(log_->viewport()->mapToGlobal(pos)) == remove)
		{
			deleteSelectedQsos();
		}
	}

	void MainWindow::refitLogColumns()
	{
		static constexpr std::array<int, 7> shares{150, 110, 90, 60, 60, 110, 130};
		const int total = std::accumulate(shares.begin(), shares.end(), 0);
		const int available = std::max(1, log_->viewport()->width());
		int used = 0;
		for (int c = 0; c < int(shares.size()); ++c)
		{
			const int width = c + 1 < int(shares.size()) ? available * shares[c] / total : available - used;
			log_->setColumnWidth(c, width);
			used += width;
		}
	}

	bool MainWindow::eventFilter(QObject *watched, QEvent *event)
	{
		if (watched == log_->viewport() && event->type() == QEvent::Resize)
		{
			refitLogColumns();
		}
		return QMainWindow::eventFilter(watched, event);
	}


	bool MainWindow::sessionActive()
	{
		return bool(sim_ || radio_);
	}

	void MainWindow::updateControls()
	{
		const bool active = sessionActive();
		const bool radio = bool(radio_);

		callCq_->setEnabled(active);
		callCq_->setText(active && role_->currentIndex() == 0 ? "Stop CQ" : "Call CQ");
		start_->setText(sim_?"Stop simulator":"Start simulator");

		start_->setEnabled(!live_ && !radio_);
		receive_->setEnabled(!active && !work_.valid());
		radioStart_->setEnabled(!active && !live_ && !work_.valid());
		stop_->setEnabled(active || live_);
		role_->setVisible(false);
		profile_->setEnabled(!active);
		callsign_->setEnabled(!active);
		locator_->setEnabled(!active);
		preset_->setEnabled(active && !transmitter_.busy());
		dial_->setEnabled(active && !transmitter_.busy());
		workDupes_->setEnabled(!active);
		simultaneous_->setEnabled(!active);
		useLocators_->setEnabled(!active);
		simulatedNoise_->setEnabled(!active);
		queueSize_->setEnabled(!active);
		retries_->setEnabled(!active);
		invitationSeconds_->setEnabled(!active);

		if (radio)
		{
			sessionState_->setText("Radio Active");
		}
		else if (sim_)
		{
			sessionState_->setText("Simulator Active");
		}
		else
		{
			sessionState_->setText("Simulator Idle");
		}

		const QColor back = radio ? QColor(227,244,247):active?QColor(220,246,231):QColor(245,247,249);

		sessionState_->setStyleSheet(QString("background:%1;color:%2; border:1px solid #aab6c4; padding:8px;")
						.arg(back.name()).arg((radio?QColor(34,104,128):active?QColor(24,121,70):QColor(112,123,137)).name()));
	}

	std::optional<qint64> MainWindow::dialFrequencyHz(bool* valid = nullptr)
	{
		bool ok = false;
		const auto value = dial_->text().trimmed().replace(',','.').toDouble(&ok)*1000.;

		if(valid)
		{
			*valid = ok && std::isfinite(value) && value>0;
		}
		return ok&&std::isfinite(value)&&value>0?std::optional<qint64>(std::llround(value)):std::nullopt;
	}

	void MainWindow::begin(std::optional<unsigned> seed={}, bool preserve = false)
	{
		if (work_.valid() || !flushLog())
		{
			return;
		}

		const auto config = sessionSettings();
		if (!config)
		{
			return;
		}

		const auto &s = *config;

		if (preserve)
		{
			contacts_.clear();
			rowGeneration_.clear();
			qso_->setRowCount(0);
			cq_->setRowCount(0);
			updateMonitor();
		}
		else
		{
			clear();
		}

		queuedCalls_.clear();
		pendingTarget_.reset();
		invitationIds_.clear();
		selected_.clear();
		operator_ = Misc::text(s.callsign);
		sessionStarted_ = QDateTime::currentDateTimeUtc();
		sessionHz_ = dialFrequencyHz().value_or(14077000);
		sim_ = std::make_shared<Simulator>(s,seed?*seed:std::random_device{}());
		status_->setText(s.searchAndPounce?"S&P: double-click a CQ row to queue it.":"CQ simulator running.");
		start_->setEnabled(false);
		receive_->setEnabled(false);
		radioStart_->setEnabled(false);
		stop_->setEnabled(true);
		role_->setEnabled(false);
		profile_->setEnabled(false);
		clock_.start();
		elapsed_->setText("Elapsed: 00:00:00");
		elapsed_->setVisible(true);
		current_ = 0;
		debt_ = .25;

		updateControls();
	}

	void MainWindow::beginInput(bool radio = false, bool preserve = false)
	{
		if (work_.valid() || sim_ || live_ || transmitter_.settling())
		{
			return;
		}
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
		const QMicrophonePermission mic;
		switch (qApp->checkPermission(mic))
		{
			case Qt::PermissionStatus::Undetermined:
				qApp->requestPermission(mic, this, [this, radio](const QPermission &result)
				{
					if (sim_ || live_)
					{
						return;
					}

					if (result.status() == Qt::PermissionStatus::Granted)
					{
						beginInput(radio);
					}
					else
					{
						status_->setText("Microphone access was not granted.");
					}
				});
				return;
			case Qt::PermissionStatus::Denied:
				status_->setText("Microphone access is denied by the operating system.");
				return;
			case Qt::PermissionStatus::Granted:
				break;
		}
#endif

		if (inputDevices_.empty())
		{
			inputDevices_ = QMediaDevices::audioInputs();
			for (const auto &d:inputDevices_)
			{
				inputDevice_->addItem(d.description());
			}
		}

		std::optional<SimulationSettings> config;

		if (radio)
		{
			if (rig_.busy() || !verifiedHz_)
			{
				status_->setText("Read or verify the radio frequency under Rig first.");
				return;
			}

			if (!flushLog())
			{
				return;
			}

			config = sessionSettings();
			if (!config)
			{
				return;
			}

			if (txDevice_->currentIndex()<=0)
			{
				status_->setText("Select a dedicated radio TX output under Audio.");
				return;
			}

			if (QMessageBox::question(this,"Enable radio transmission",QString("Start %1 and allow Brutus to key the radio on %2 Hz using %3?")
				.arg(config->searchAndPounce?"S&P":"CQ").arg(*verifiedHz_).arg(txDevice_->currentText()),QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)
			{
				return;
			}

			const auto error = transmitter_.open(devices_.value(txDevice_->currentIndex()-1),quint16(port_->value()),[this](QString message)
			{
				stop();
				status_->setText(message);
			});

			if (!error.isEmpty())
			{
				status_->setText(error);
				return;
			}
		}

		const auto error = input_.start(inputDevices_.value(inputDevice_->currentIndex()));
		if (!error.isEmpty())
		{
			transmitter_.stop();
			status_->setText(error);
			return;
		}

		if (preserve)
		{
			contacts_.clear();
			rowGeneration_.clear();
			qso_->setRowCount(0);
			cq_->setRowCount(0);
		}
		else
		{
			clear();
		}

		queuedCalls_.clear();
		invitationIds_.clear();
		selected_.clear();
		pendingTarget_.reset();
		receivedSamples_ = captureSamples_ = 0;
		liveFrames_ = 0;
		captureWatch_.start();

		live_ = std::make_shared<Receiver>();
		if (config)
		{
			operator_ = Misc::text(config->callsign);
			sessionHz_ = *verifiedHz_;
			sessionStarted_ = QDateTime::currentDateTimeUtc();
			radio_ = std::make_unique<OnAirSession>(*config,std::random_device{}());
		}

		start_->setEnabled(false);
		receive_->setEnabled(false);
		radioStart_->setEnabled(false);
		stop_->setEnabled(true);
		inputDevice_->setEnabled(false);
		role_->setEnabled(!radio);
		profile_->setEnabled(!radio);
		txDevice_->setEnabled(!radio);
		port_->setEnabled(!radio);
		status_->setText(radio?(config->searchAndPounce?"Radio S&P: double-click a CQ to call.":"Radio CQ running."):"Live audio input - receive only");

		updateControls();
	}

	void MainWindow::stop()
	{
		transmitter_.stop();
		radio_.reset();
		pendingCompletion_.clear();
		sim_.reset();
		live_.reset();
		input_.stop();
		inputPending_.clear();
		selected_.clear();
		current_ = debt_ = 0;

		updateMonitor();

		start_->setEnabled(!work_.valid());
		receive_->setEnabled(!work_.valid());
		radioStart_->setEnabled(false);
		stop_->setEnabled(false);
		role_->setEnabled(true);
		profile_->setEnabled(true);
		inputDevice_->setEnabled(true);
		txDevice_->setEnabled(true);
		port_->setEnabled(true);
		pendingTarget_.reset();
		queuedCalls_.clear();
		status_->setText("Stopped");

		updateControls();
	}

	void MainWindow::clear()
	{
		contacts_.clear();
		rowGeneration_.clear();
		invitationIds_.clear();
		selected_.clear();
		pendingTarget_.reset();
		queuedCalls_.clear();
		elapsed_->setText("Elapsed: 00:00:00");
		elapsed_->setVisible(false);
		current_ = debt_ = 0;
		cq_->setRowCount(0);
		qso_->setRowCount(0);
		events_->setRowCount(0);
		waterfall_->clear();
		metrics_->clear();
	}

	void MainWindow::showStep(const SimulationStatus &s)
	{
		cq_->setUpdatesEnabled(false);
		qso_->setUpdatesEnabled(false);
		events_->setUpdatesEnabled(false);
		const auto confirmed = std::max(0, s.confirmed-static_cast<int>(pendingCompletion_.size()));
		metrics_->setText(QString("QSOs: %1, Lost: %2; Estimated rate: %3 QSO/h")
			.arg(confirmed)
			.arg(s.unconfirmed)
			.arg(s.elapsed > 0 ? std::lround(confirmed*3600/s.elapsed) : 0));
		waterfall_->append(s.pcm, s.ownHz, s.ownWidth);

		if (role_->currentIndex() == 1)
		{
			std::unordered_set<std::uint16_t> live;
			for (const auto &i:s.invitations)
			{
				const auto call = Misc::text(i.name);
				int row = 0;
				for(; row<cq_->rowCount(); ++row)
				{
					if(cq_->item(row, 0) && std::uint16_t(cq_->item(row, 0)->data(Qt::UserRole).toUInt()) == i.id)
					{
						break;
					}
				}
				if(row == cq_->rowCount())
				{
					cq_->insertRow(row);

					for(int c=0; c<cq_->columnCount(); ++c)
					{
						cq_->setItem(row, c, new QTableWidgetItem);
					}
				}

				const QStringList values
				{
					call,
					Misc::text(i.locator),
					QString::number(i.hz),
					QString::number(i.snr),
					Misc::text(speedName(i.speed)),
					QString::number(i.bandwidth) + " Hz"
				};

				for (int col=0; col<values.size(); ++col)
				{
					auto *item = cq_->item(row, col);
					if (!item)
					{
						item = new QTableWidgetItem;
						cq_->setItem(row, col, item);
					}
					item->setText(values[col]);
				}

				cq_->item(row, 0)->setData(Qt::UserRole, int(i.id));
				if(cq_->item(row, 0)->data(Qt::UserRole+3).toDouble() != i.heardAt)
				{
					cq_->item(row, 0)->setData(Qt::UserRole+3, i.heardAt);
					cq_->item(row, 0)->setData(Qt::UserRole+1, QDateTime::currentMSecsSinceEpoch());
				}

				const bool queued = queuedCalls_.contains(call) || std::find(selected_.begin(), selected_.end(), i.id) != selected_.end();
				for (int col=0; col<cq_->columnCount(); ++col)
				{
					cq_->item(row, col)->setBackground(queued?QColor(255, 166, 43):QBrush());
				}
				invitationIds_[call] = i.id;
				live.insert(i.id);
			}

			for (int row = cq_->rowCount() - 1; row >= 0; --row)
			{
				if (!cq_->item(row, 0))
				{
					continue;
				}
				const auto id = std::uint16_t(cq_->item(row, 0)->data(Qt::UserRole).toUInt());
				if (!live.contains(id) && !queuedCalls_.contains(cq_->item(row, 0)->text()))
				{
					cq_->removeRow(row);
				}
			}
		}

		for (const auto &f:s.frames)
		{
			line(events_,
			{
				QString::number(f.endSeconds, 'f', 2),
				Misc::text(f.isSignoff() ? "73" : kindName(f.kind())),
				Misc::text(f.callsign()),
				QString::number(f.carrierHz),
				QString::number(f.snr)
			});
		}

		for (const auto &u:s.updates)
		{
			if (u.activity == Activity::batch)
			{
				continue;
			}

			if (u.activity == Activity::ownCq)
			{
				if (cq_->rowCount() >= 500)
				{
					cq_->removeRow(cq_->rowCount()-1);
				}
				cq_->insertRow(0);
				const auto speed = u.speed.value_or(speeds.at(profile_->currentIndex()));
				const QStringList values
				{
					Misc::text(u.station),
					Misc::text(u.locator),
					QString::number(u.hz),
					"",
					Misc::text(speedName(speed)),
					u.bandwidth > 0 ? QString::number(u.bandwidth) + " Hz" : ""
				};
				for(int c=0; c<values.size(); ++c)	
				{
					auto *item = new QTableWidgetItem(values[c]);
					item->setData(Qt::UserRole+1, QDateTime::currentMSecsSinceEpoch());
					if(c == 0)
					{
						item->setData(Qt::UserRole, 0);
					}
					cq_->setItem(0, c, item);
				}
				waterfall_->setWindow(u.hz, u.bandwidth);
				cq_->scrollToTop();
				continue;
			}

			const auto name = Misc::text(u.station);
			if (u.activity == Activity::localQueued)
			{
				queuedCalls_.insert(name);
			}

			if (u.activity == Activity::calling)
			{
				queuedCalls_.erase(name);
			}

			int row = 0;
			for (; row<qso_->rowCount(); ++row)
			{
				if (qso_->item(row, 0)->text() == name)
				{
					break;
				}
			}

			if (row == qso_->rowCount())
			{
				qso_->insertRow(row);
				for (int c=0; c<qso_->columnCount(); ++c)
				{
					qso_->setItem(row, c, new QTableWidgetItem);
				}
			}

			qso_->item(row, 0)->setText(name);
			if (!u.locator.empty())
			{
				qso_->item(row, 1)->setText(Misc::text(u.locator));
			}
			qso_->item(row, 2)->setText(QString::number(u.hz));
			qso_->item(row, 3)->setText(Misc::text(activities[static_cast<int>(u.activity)]));

			if (u.speed)
			{
				qso_->item(row, 4)->setText(Misc::text(speedName(*u.speed)));
			}

			if (u.sent)
			{
				qso_->item(row, 5)->setText(QString::number(*u.sent));
			}

			if (u.received)
			{
				qso_->item(row, 6)->setText(QString::number(*u.received));
			}

			if (u.activity == Activity::localQueued || u.activity == Activity::queued)
			{
				for (int c=0; c<qso_->columnCount(); ++c)
				{
					qso_->item(row, c)->setBackground(QColor(255, 166, 43));
				}
			}
			else if (u.activity == Activity::calling || u.activity == Activity::armed)
			{
				for (int c=0; c<qso_->columnCount(); ++c)
				{
					qso_->item(row, c)->setBackground(QBrush());
				}
			}

			const auto at = sessionStarted_.addMSecs(std::llround(s.elapsed*1000));

			if (u.activity == Activity::queued ||
				u.activity == Activity::calling ||
				u.activity == Activity::localQueued)
			{
				contacts_.try_emplace(name, at);
				rowGeneration_[name] = ++nextGeneration_;
			}

			if (const auto it = contacts_.find(name); it!=contacts_.end())
			{
				qso_->item(row, 7)->setText(formatDuration(it->second.msecsTo(at)));
			}

			if (u.activity == Activity::localQueued &&
				pendingTarget_ == std::uint16_t(Misc::stationId(u.station)))
			{
				pendingTarget_.reset();
			}

			if (u.activity == Activity::complete)
			{
				const auto started = contacts_.find(name);
				logPending_.push_back(
				{
					name,
					operator_,
					sessionHz_,
					started == contacts_.end() ? at : started->second,
					at,
					u.sent,
					u.received,
					bool(sim_)
				});
			}

			if (u.activity == Activity::complete ||
				u.activity == Activity::ended ||
				u.activity == Activity::resendConfirmed)
			{
				queuedCalls_.erase(name);
				contacts_.erase(name);
				const auto generation = rowGeneration_[name] = ++nextGeneration_;

				QTimer::singleShot(10000, this, [this, name, generation]
				{
					const auto current = rowGeneration_.find(name);
					if(current == rowGeneration_.end() || current->second != generation)
					{
						return;
					}
					for(int row=0; row<qso_->rowCount(); ++row)
					{
						if(qso_->item(row, 0) && qso_->item(row, 0)->text() == name)
						{
							qso_->removeRow(row);
							rowGeneration_.erase(current);
							break;
						}
					}
				});
			}
		}

		cq_->setUpdatesEnabled(true);
		qso_->setUpdatesEnabled(true);
		events_->setUpdatesEnabled(true);

		if (!flushLog())
		{
			const auto message = status_->text();
			stop();
			status_->setText(message);
		}
	}

	QString MainWindow::formatDuration(const qint64 milliseconds)
	{
		const auto seconds = std::max<qint64>(0, milliseconds/1000);
		return QString("%1:%2:%3")
				.arg(seconds/3600, 2, 10, QChar('0'))
				.arg((seconds/60)%60, 2, 10, QChar('0'))
				.arg(seconds%60, 2, 10, QChar('0'));
	}

	void MainWindow::tick()
	{
		if(sim_ && !work_.valid() && clock_.isValid())
		{
			debt_ = std::min(1., debt_ + clock_.restart()/1000.*pace_->value());
			if(debt_ >= .25)
			{
				const auto next = current_ + .25;
				const auto selected = selected_;
				selected_.clear();
				auto sim = sim_;
				work_ = std::async(std::launch::async, [sim, next, selected]()
				{
					return sim->advance(next, selected);
				});
			}
		}

		if(work_.valid() && work_.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
		{
			try
			{
				const auto s = work_.get();
				if(sim_)
				{
					current_ = s.elapsed;
					debt_ = std::max(0., debt_-.25);
					if(listen_->isChecked() && pace_->value()==1)
					{
						if(monitorRunning_)
						{
							playback_.append(s.pcm);
						}
						else
						{
							reserve_.insert(reserve_.end(), s.pcm.begin(), s.pcm.end());
							if(reserve_.size() >= 3*sampleRate/4)
							{
								if(devices_.isEmpty())
								{
									devices_ = QMediaDevices::audioOutputs();
									for(const auto &d:devices_)
									{
										device_->addItem(d.description());
										txDevice_->addItem(d.description());
									}
									if(!devices_.isEmpty())
									{
										const auto def = devices_.indexOf(QMediaDevices::defaultAudioOutput());
										device_->setCurrentIndex(def >= 0 ? int(def) : 0);
									}
								}
								const auto dev = device_->currentIndex() >= 0
										? devices_.value(device_->currentIndex())
										: QMediaDevices::defaultAudioOutput();
								const auto error = playback_.start(dev);
								if(error.isEmpty())
								{
									monitorRunning_ = true;
									playback_.append(reserve_);
									reserve_.clear();
								}
								else
								{
									qWarning() << "playback_.start failed: " << error;
									reserve_.clear();
									listen_->setChecked(false);
									status_->setText(error);
								}
							}	
						}
					}
					showStep(s);
				}
			}
			catch(const std::exception &e)
			{
				stop();
				status_->setText(QString::fromUtf8(e.what()));
			}
		}

		if (live_)
		{
			std::vector<std::int16_t> audio;
			audio.swap(inputPending_);

			if(!audio.empty())
			{
				current_ += double(audio.size())/sampleRate;
				SimulationStatus step;
				step.elapsed = current_;
				step.pcm = audio;
				live_->feed(audio, [&](const Frame &f)
				{
					step.frames.push_back(f);
				});

				if(radio_)
				{
					radio_->observe(audio);
					std::vector<std::uint16_t> queued(selected_.begin(), selected_.end());
					selected_.clear();
					OnAirStep onAir = radio_->advance(current_, step.frames, queued);
					onAir.display.pcm = step.pcm;
					onAir.display.elapsed = current_;
					transmitter_.append(std::move(onAir.transmissions));
					step = std::move(onAir.display);
				}

				if(listen_->isChecked())
				{
					if(monitorRunning_)
					{
						playback_.append(audio);
					}
					else
					{
						reserve_.insert(reserve_.end(), audio.begin(), audio.end());
						if(reserve_.size() >= sampleRate/8)
						{
							const auto dev = device_->currentIndex() >= 0
									? devices_.value(device_->currentIndex())
									: QMediaDevices::defaultAudioOutput();
							const auto error = playback_.start(dev);
							if(error.isEmpty())
							{
								monitorRunning_ = true;
								playback_.append(reserve_);
								reserve_.clear();
							}
							else
							{
								qWarning() << "Live playback_.start failed: " << error;
								reserve_.clear();
								listen_->setChecked(false);
								status_->setText(error);
							}
						}
					}
				}
				showStep(step);
			}

			transmitter_.service(current_);

		}

		if(sim_ || live_)
		{
			const auto ms = qint64(std::llround(current_*1000));
			const auto totalSeconds = ms/1000;
			const auto hours = totalSeconds/3600;
			const auto minutes = (totalSeconds/60)%60;
			const auto seconds = totalSeconds%60;
			elapsed_->setText(QString("Elapsed: %1:%2:%3")
					.arg(hours,2,10,QChar('0'))
					.arg(minutes,2,10,QChar('0'))
					.arg(seconds,2,10,QChar('0')));
		}

		if(listen_->isChecked() && !playback_.pump())
		{
			qWarning() << "playback_.pump() returned false";
			listen_->setChecked(false);
			status_->setText("Audio output stopped: device stalled or disconnected.");
		}
	}

	void MainWindow::closeEvent(QCloseEvent* event)
	{
		if (transmitter_.settling())
		{
			stop();
			status_->setText("Waiting for PTT OFF confirmation. Close again once the radio is unkeyed.");
			event->ignore();
			return;
		}

		if (transmitter_.faulted() && QMessageBox::warning(this,"PTT OFF not confirmed",
			"Verify on the radio that PTT is off before closing. Close anyway?",
			QMessageBox::Yes | QMessageBox::No,QMessageBox::No) != QMessageBox::Yes)
		{
			event->ignore();
			return;
		}

		if (!logPending_.empty() && !flushLog() && QMessageBox::warning(this, "Unsaved contacts",
			"The ADIF log could not be saved. Close without saving these contacts?",
			QMessageBox::Yes | QMessageBox::No,
			QMessageBox::No) != QMessageBox::Yes)
		{
			event->ignore();
			return;
		}

		remote_.stop();
		settings_.setValue("window/geometry", saveGeometry());
		QMainWindow::closeEvent(event);
	}


	void MainWindow::applyWebServer()
	{
		remote_.stop();
		if (!webEnabled_->isChecked())
		{
			return;
		}
		QString error;
		if (remote_.start(quint16(webPort_->value()), &error))
		{
			status_->setText(QString("Web server listening on port %1.").arg(webPort_->value()));
		}
		else
		{
			status_->setText(QString("Web server could not use port %1: %2").arg(webPort_->value()).arg(error));
		}
	}

	QByteArray MainWindow::remoteWaterfallPng()
	{
		QByteArray png;
		QBuffer buffer(&png);
		buffer.open(QIODevice::WriteOnly);
		waterfall_->grab().toImage().save(&buffer, "PNG");
		return png;
	}

	QJsonObject MainWindow::remoteState()
	{
		const bool active = sessionActive();
		const bool radio = bool(radio_);
		const QColor back = radio ? QColor(227,244,247) : active ? QColor(220,246,231) : QColor(245,247,249);
		const QColor fore = radio ? QColor(34,104,128) : active ? QColor(24,121,70) : QColor(112,123,137);

		QJsonObject session;
		session.insert(QStringLiteral("text"), sessionState_->text());
		session.insert(QStringLiteral("background"), back.name());
		session.insert(QStringLiteral("foreground"), fore.name());

		const auto elapsed = elapsed_->isHidden() ? QString() : elapsed_->text();

		QJsonObject callCq;
		callCq.insert(QStringLiteral("text"), callCq_->text());
		callCq.insert(QStringLiteral("enabled"), callCq_->isEnabled());
		callCq.insert(QStringLiteral("background"), QString(callCq_->isEnabled() ? "#1c65e1" : "#c0cfe6"));

		QJsonObject simulator;
		simulator.insert(QStringLiteral("text"), start_->text());
		simulator.insert(QStringLiteral("enabled"), start_->isEnabled());
		simulator.insert(QStringLiteral("active"), bool(sim_));

		// While connected, radioStart_ is disabled; the Stop button performs the disconnect.
		QJsonObject radioButton;
		radioButton.insert(QStringLiteral("text"), QString(radio ? "Disconnect radio" : "Connect radio"));
		radioButton.insert(QStringLiteral("enabled"), radio ? stop_->isEnabled() : radioStart_->isEnabled());

		QJsonObject frequency;
		frequency.insert(QStringLiteral("text"), dial_->text());
		frequency.insert(QStringLiteral("enabled"), dial_->isEnabled());
		frequency.insert(QStringLiteral("readOnly"), dial_->isReadOnly() || rig_.busy());

		QJsonObject state;
		state.insert(QStringLiteral("status"), status_->text());
		state.insert(QStringLiteral("session"), session);
		state.insert(QStringLiteral("elapsed"), elapsed.isEmpty() ? QJsonValue() : QJsonValue(elapsed));
		state.insert(QStringLiteral("callCq"), callCq);
		state.insert(QStringLiteral("simulator"), simulator);
		state.insert(QStringLiteral("radio"), radioButton);
		state.insert(QStringLiteral("initialSpeed"), remoteOptions(preferred_));
		state.insert(QStringLiteral("preset"), remoteOptions(preset_));
		state.insert(QStringLiteral("frequency"), frequency);
		state.insert(QStringLiteral("cq"), remoteTable(cq_, active));
		state.insert(QStringLiteral("qso"), remoteTable(qso_, false));
		QJsonObject panels;
		panels.insert(QStringLiteral("rig"), remotePanel(QStringLiteral("rig")));
		panels.insert(QStringLiteral("audio"), remotePanel(QStringLiteral("audio")));
		panels.insert(QStringLiteral("settings"), remotePanel(QStringLiteral("settings")));
		state.insert(QStringLiteral("panels"), panels);
		state.insert(QStringLiteral("log"), remoteLog());
		return state;
	}

	RemoteWebServer::CommandResult MainWindow::remoteCommand(const QString &command, const QJsonValue &value)
	{
		const auto reject = [this]
		{
			return RemoteWebServer::CommandResult{false, status_->text()};
		};

		if (QApplication::activeModalWidget())
		{
			return reject();
		}

		if (command == "callCq")
		{
			if (!callCq_->isEnabled() || transmitter_.busy() || work_.valid())
			{
				return reject();
			}
			callCq_->click();
			return {true, status_->text()};
		}

		if (command == "simulator")
		{
			if (!start_->isEnabled())
			{
				return reject();
			}
			const bool starting = !sim_;
			start_->click();
			return {bool(sim_) == starting, status_->text()};
		}

		if (command == "radio")
		{
			if (radio_)
			{
				if (!stop_->isEnabled())
				{
					return reject();
				}
				stop_->click();
				return {!radio_, status_->text()};
			}
			if (!radioStart_->isEnabled())
			{
				return reject();
			}
			radioStart_->click();
			return {true, status_->text()};
		}

		if (command == "initialSpeed" || command == "preset")
		{
			QComboBox *box = command == "preset" ? preset_ : preferred_;
			const int index = value.toInt(-1);
			if (!value.isDouble() || index < 0 || index >= box->count())
			{
				return {false, QStringLiteral("Choose one of the listed options.")};
			}
			if (!box->isEnabled())
			{
				return reject();
			}
			box->setCurrentIndex(index);
			return {true, QString(command == "preset" ? "Band preset: " : "Initial speed: ") + box->currentText()};
		}

		if (command == "frequency")
		{
			if (!value.isString())
			{
				return {false, QStringLiteral("Frequency must be a string in kHz.")};
			}
			if (!dial_->isEnabled() || dial_->isReadOnly() || rig_.busy())
			{
				return reject();
			}
			const auto text = value.toString();
			dial_->setText(text);
			emit dial_->textEdited(text);
			emit dial_->editingFinished();
			return {bool(dialFrequencyHz()), status_->text()};
		}

		if (command == "queue")
		{
			if (!value.isString())
			{
				return {false, QStringLiteral("Callsign must be a string.")};
			}
			if (!sim_ && !radio_)
			{
				return reject();
			}
			const auto call = value.toString();
			for (int row = 0; row < cq_->rowCount(); ++row)
			{
				const auto *item = cq_->item(row, 0);
				if (item && item->text() == call && item->data(Qt::UserRole).toUInt() != 0)
				{
					// Emits the signal a double-click produces, so the existing queueing handler runs unchanged.
					emit cq_->cellDoubleClicked(row, 0);
					return {true, status_->text()};
				}
			}
			return {false, QStringLiteral("That caller is no longer in the CQ list.")};
		}

		if (command == "set")
		{
			return remoteSet(value.toObject());
		}

		if (command == "click")
		{
			return remoteClick(value.toObject());
		}

		// The Rig tab asks for this when it is selected; the Qt window keeps its own tab, so there is nothing to do.
		if (command == "openRig")
		{
			return {true, status_->text()};
		}

		return {false, QStringLiteral("Unknown command: ") + command};
	}

	MainWindow::MainWindow()
	{
		setWindowTitle("Brutus");
		resize(1170, 750);
		auto *tabs = new BrutusTabs;
		tabs_ = tabs;
		setCentralWidget(tabs);

		auto *operation = new QWidget;
		tabs->addTab(operation,"Operation");
		setWindowTitle("Brutus");
		resize(1280, 700);
		setMinimumSize(1280, 650);

		if(settings_.contains("window/geometry"))
		{
			restoreGeometry(settings_.value("window/geometry").toByteArray());
		}

		auto *op = new QVBoxLayout(operation);
		op->setContentsMargins(8, 8, 8, 8);

		role_->addItems(
		{
			"CQ",
			"S&P"
		});
		role_->setCurrentIndex(1);
		role_->hide();

		auto *controls = new QHBoxLayout;
		callCq_->setMinimumSize(130, 62);
		callCq_->setStyleSheet("QPushButton{border:1px solid #1c65e1;font-weight:bold;padding:10px 18px;} QPushButton:disabled{background:#c0cfe6;border-color:#c0cfe6;}");
		controls->addWidget(callCq_);

		auto *frequencyCard = new QWidget;
		auto card = new QGridLayout(frequencyCard);

		frequencyCard->setStyleSheet("QWidget{border:1px solid #d2dae2;}");

		for (auto speed:speeds)
		{
			profile_->addItem(QString("%1 (%2 s)")
				.arg(Misc::text(speedName(speed)))
				.arg(frameSeconds(speed), 0, 'f', 2));
		}

		profile_->setCurrentIndex(std::clamp(settings_.value("speed", 0).toInt(), 0, 3));

		/* "Initial speed" and dropdown select */

		preferred_->addItems(
		{
			"Weaker signals",
			"Fastest modes",
			"Strongest SNR",
			"Random"
		});
		preferred_->setCurrentIndex(std::clamp(settings_.value("preferred", 1).toInt(), 0, 3));
		preferred_->setMinimumWidth(175);

		auto prefLabel = new QLabel("Initial speed");
		prefLabel->setStyleSheet("QWidget{border:0px;}");

		auto *prefMode = new QVBoxLayout;
		prefMode->addWidget(prefLabel);
		prefMode->addWidget(preferred_);
		card->addLayout(prefMode, 0 ,0);


		/* "Band preset" and dropdown select */

		preset_->addItems(
		{
			"20m - 14077 kHz",
			"Custom"
		});
		preset_->setCurrentIndex(settings_.value("preset", 0).toInt());
		preset_->setMinimumWidth(175);

		auto lbBandPreset = new QLabel("Band preset");
		lbBandPreset->setStyleSheet("QWidget{border:0px;}");

		auto *bandPref = new QVBoxLayout;
		bandPref->addWidget(lbBandPreset);
		bandPref->addWidget(preset_);
		card->addLayout(bandPref, 0, 1);


		/* "Manual frequency" and input box */

		dial_->setText(settings_.value("dialKhz", "14077.000").toString());
		dial_->setMaximumWidth(110);


		auto lblDialFreq = new QLabel("Dial frequency");
		lblDialFreq->setStyleSheet("QWidget{border:0px;}");
		auto *dialFreq = new QVBoxLayout;
		dialFreq->addWidget(lblDialFreq);
		dialFreq->addWidget(dial_);
		card->addLayout(dialFreq, 0, 2);


		/*  */

		controls->addWidget(frequencyCard);
		controls->addStretch();
		sessionState_->setMinimumSize(190, 44);
		sessionState_->setAlignment(Qt::AlignCenter);
		controls->addWidget(sessionState_);

		radioStart_->setMinimumSize(190, 62);
		start_->setMinimumSize(190, 62);

		controls->addWidget(radioStart_);
		controls->addWidget(start_);
		op->addLayout(controls);

		auto *upper = new QSplitter(Qt::Vertical);
		upper->setHandleWidth(6);
		upper->addWidget(waterfall_);
		auto *activity = new QSplitter(Qt::Horizontal);
		activity->setHandleWidth(6);
		activity->addWidget(cq_);
		activity->addWidget(qso_);
		activity->addWidget(events_);
		activity->setSizes(
		{
			settings_.value("split/cq", 430).toInt(),
			settings_.value("split/qso", 620).toInt(),
			0
		});
		connect(activity, &QSplitter::splitterMoved, this, [this, activity](int, int)
		{
			const auto sizes = activity->sizes();
			settings_.setValue("split/cq", sizes.value(0));
			settings_.setValue("split/qso", sizes.value(1));
		});

		upper->addWidget(activity);
		upper->setSizes(
		{
			settings_.value("split/waterfall", 330).toInt(),
			settings_.value("split/activity", 280).toInt()
		});
		connect(upper, &QSplitter::splitterMoved, this, [this, upper](int, int)
		{
			settings_.setValue("split/waterfall", upper->sizes().value(0));
			settings_.setValue("split/activity", upper->sizes().value(1));
		});
		op->addWidget(upper, 1);

		setupTable(cq_,
		{
			"Call",
			"Locator",
			"QRG",
			"SNR",
			"Speed",
			"BW"
		});
		setupTable(qso_,
		{
			"Call",
			"Locator",
			"QRG",
			"Status",
			"Speed",
			"Snt",
			"Rcv",
			"Elapsed"
		});
		setupTable(events_,
		{
			"Time (s)",
			"Type",
			"Station",
			"QRG",
			"SNR"
		});

		qso_->horizontalHeader()->setStretchLastSection(true);
		cq_->horizontalHeader()->setStretchLastSection(true);

		log_->setColumnCount(7);
		log_->setHorizontalHeaderLabels({"Started (UTC)", "Call", "MHz", "Sent", "Rcvd", "Operator", "Protocol"});
		log_->setSelectionBehavior(QAbstractItemView::SelectRows);
		log_->setEditTriggers(QAbstractItemView::NoEditTriggers);
		log_->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
		log_->viewport()->installEventFilter(this);
		logPage_ = new QWidget;
		auto *logLayout = new QVBoxLayout(logPage_);
		logLayout->setContentsMargins(8, 8, 8, 8);
		auto *logButtons = new QHBoxLayout;
		auto *exportAll = new QPushButton("Export all");
		auto *clearButton = new QPushButton("Clear log");
		exportSelected_->setEnabled(false);
		logButtons->addWidget(exportAll);
		logButtons->addWidget(exportSelected_);
		logButtons->addWidget(clearButton);
		logButtons->addStretch();
		connect(exportAll, &QPushButton::clicked, this, &MainWindow::exportAllLog);
		connect(exportSelected_, &QPushButton::clicked, this, &MainWindow::exportSelectedLog);
		connect(clearButton, &QPushButton::clicked, this, &MainWindow::clearLog);
		connect(log_, &QTableWidget::itemSelectionChanged, this, [this]
		{
			exportSelected_->setEnabled(!log_->selectedItems().isEmpty());
		});
		log_->setSelectionMode(QAbstractItemView::ExtendedSelection);
		log_->setContextMenuPolicy(Qt::CustomContextMenu);
		connect(log_, &QWidget::customContextMenuRequested, this, &MainWindow::showLogMenu);
		logLayout->addLayout(logButtons);
		logLayout->addWidget(log_);
		loadLogRows();
		refitLogColumns();
		connect(tabs_, &QTabWidget::currentChanged, this, [this]
		{
			if (tabs_->currentWidget() == logPage_)
			{
				status_->setText(QString("QSOs in log: %1").arg(log_->rowCount()));
			}
		});
		auto *statusBar = new QHBoxLayout;
		statusBar->addWidget(metrics_, 1);
		statusBar->addWidget(elapsed_);
		elapsed_->hide();
		op->addLayout(statusBar);
		status_->setFrameStyle(QFrame::StyledPanel|QFrame::Plain);
		status_->setContentsMargins(4, 3, 4, 3);
		op->addWidget(status_);
		op->addWidget(listen_);

		connect(preset_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int index)
		{
			settings_.setValue("preset", index);
			if(index == 0)
			{
				dial_->setText("14077.000");
			}
		});

		connect(dial_, &QLineEdit::textEdited, this, [this]
		{
			if(preset_->currentIndex() != 1)
			{
				preset_->setCurrentIndex(1);
			}
		});
		connect(dial_, &QLineEdit::editingFinished, this, [this]
		{
			bool ok = false;
			if(auto hz = dialFrequencyHz(&ok))
			{
				settings_.setValue("dialKhz", dial_->text());
				if(radio_)
				{
					if((transmitter_.busy() || rig_.busy()))
					{
						if(!sim_)
						{
							status_->setText("Wait until transmission is idle before retuning.");
							return;
						}
					}
					rig_.request(quint16(port_->value()), hz, [this](qint64 actual, QString error)
					{
						if(!error.isEmpty())
						{
							status_->setText(error);
						}
						else
						{
							verifiedHz_ = actual;
							sessionHz_ = actual;
							status_->setText(QString("Retuned radio to %1 Hz.").arg(actual));
						}
					});
				}
			}
			else if(!dial_->text().trimmed().isEmpty())
			{
				status_->setText("Enter a valid dial frequency in kHz.");
			}
		});
		auto *options = new QWidget;
		tabs->addTab(options,"Settings");
		auto *form = new QFormLayout(options);
		callsign_->setText(settings_.value("callsign", "N0CALL").toString());
		callsign_->setMaxLength(19);
		form->addRow("Callsign", callsign_);
		locator_->setText(settings_.value("locator").toString());
		locator_->setMaxLength(6);
		form->addRow("Locator (4 or 6 characters, e.g. JO59)", locator_);

		connect(preferred_, &QComboBox::currentIndexChanged, this, [this](int index)
		{
			settings_.setValue("preferred", index);
			if(radio_)
			{
				radio_->setPreference(callerPreference());
			}
		});

		/* Group box for CQ Operation (in Settings tab) */

		auto cqOperationGroup = new QGroupBox("Queue and behaviour");
		auto cqOpFormLayout = new QFormLayout(cqOperationGroup);

		cqOpFormLayout->addRow("Startup speed", profile_);

		connect(workDupes_, &QCheckBox::toggled, this, [this](bool checked)
		{
			settings_.setValue("workDupes", checked);
		});
		connect(simultaneous_, &QCheckBox::toggled, this, [this](bool checked)
		{
			settings_.setValue("v6Simultaneous", checked);
		});
		connect(useLocators_, &QCheckBox::toggled, this, [this](bool checked)
		{
			settings_.setValue("useLocators", checked);
			cq_->setColumnHidden(1, !checked);
			qso_->setColumnHidden(1, !checked);
		});
		connect(simulatedNoise_, &QCheckBox::toggled, this, [this](bool checked)
		{
			settings_.setValue("simulatedNoise", checked);
		});

		workDupes_->setChecked(settings_.value("workDupes", true).toBool());
		simultaneous_->setChecked(settings_.value("v6Simultaneous", true).toBool());
		useLocators_->setChecked(settings_.value("useLocators", false).toBool());
		cq_->setColumnHidden(1, !useLocators_->isChecked());
		qso_->setColumnHidden(1, !useLocators_->isChecked());
		simulatedNoise_->setChecked(settings_.value("simulatedNoise", true).toBool());

		auto checkboxRow1 = new QHBoxLayout;
		checkboxRow1->addWidget(workDupes_);
		checkboxRow1->addWidget(simultaneous_);
		checkboxRow1->addWidget(useLocators_);
		checkboxRow1->addWidget(simulatedNoise_);
		checkboxRow1->addStretch();
		cqOpFormLayout->addRow(checkboxRow1);

		/* Queue size and max retries */

		queueSize_->setRange(1,32);
		queueSize_->setValue(settings_.value("queueSize", 10).toInt());

		retries_->setRange(1, 10);
		retries_->setValue(3);

		auto checkboxRow = new QHBoxLayout;
		checkboxRow->addWidget(new QLabel("Queue batch size"));
		checkboxRow->addWidget(queueSize_);
		checkboxRow->addWidget(new QLabel("Max retries per caller"));
		checkboxRow->addWidget(retries_);
		checkboxRow->addStretch();
		cqOpFormLayout->addRow(checkboxRow);

		form->addRow(cqOperationGroup);


		/* Group box for Simulator settinggs (in Settings tab) */

		auto subGB = new QGroupBox("Simulator settings");

		auto subGBlo = new QFormLayout(subGB);

		spin(subGBlo, "Fake callers", callers_, 1, 100, 40);
		spin(subGBlo, "Caller spread (Hz)", band_, 500, 2600, 2400);
		spin(subGBlo, "Simulation speed (x)", pace_, 1, 20, 1);
		spin(subGBlo, "QRM (%)", qrm_, 0, 100, 3);
		spin(subGBlo, "QRN (%)", qrn_, 0, 100, 5);
		spin(subGBlo, "QSB depth (dB)", qsb_, 0, 30, 8);
				spin(subGBlo, "CQ timeout (s)", invitationSeconds_, 30, 180, settings_.value("invitationSeconds", 30).toInt());

		form->addRow(subGB);

		auto *remoteGB = new QGroupBox("Remote control");
		auto *remoteLayout = new QFormLayout(remoteGB);
		webEnabled_->setChecked(settings_.value("web/enabled", false).toBool());
		remoteLayout->addRow(webEnabled_);
		spin(remoteLayout, "Web server port", webPort_, 1024, 65535, settings_.value("web/port", 8080).toInt());
		form->addRow(remoteGB);


//		spin(form, "Fake callers", callers_, 1, 100, 40);
//		spin(form, "Simulation speed (x)", pace_, 1, 20, 1);
//		spin(form, "QRM (%)", qrm_, 0, 100, 3);
//		spin(form, "QRN (%)", qrn_, 0, 100, 5);
//		spin(form, "QSB depth (dB)", qsb_, 0, 30, 8);
//		spin(form, "Caller spread (Hz)", band_, 500, 2600, 2400);
//		spin(form, "Queue size", queueSize_, 1, 27, settings_.value("queueSize", 10).toInt());
//		spin(form, "Max retries", retries_, 0, 10, 3);

		auto *audio = new QWidget;
		tabs->addTab(audio, "Audio");
		auto *af = new QFormLayout(audio);
		txDevice_->addItem("Select a dedicated radio output");
		devices_ = QMediaDevices::audioOutputs();

		for (const auto &d:devices_)
		{
			device_->addItem(d.description());
			txDevice_->addItem(d.description());
		}

		if(!devices_.isEmpty())
		{
			const auto def = devices_.indexOf(QMediaDevices::defaultAudioOutput());
			device_->setCurrentIndex(def >= 0 ? int(def) : 0);
		}

		af->addRow("Speaker output", device_);
		af->addRow("Radio TX output", txDevice_);

		inputDevices_ = QMediaDevices::audioInputs();
		for (const auto &d:inputDevices_)
		{
			inputDevice_->addItem(d.description());
		}

		if(!inputDevices_.isEmpty())
		{
			const auto defaultInput = inputDevices_.indexOf(QMediaDevices::defaultAudioInput());
			inputDevice_->setCurrentIndex(defaultInput >= 0 ? int(defaultInput) : 0);
		}

		af->addRow("Receiver input", inputDevice_);

		auto *rigTab = new QWidget;
		tabs->addTab(rigTab,"Rig");
		tabs->addTab(logPage_,"Log");
		tabs->tabBar()->moveTab(3, 1);
		tabs->tabBar()->moveTab(3, 2);

		auto *rf = new QFormLayout(rigTab);
		spin(rf, "Local rigctld port", port_, 1, 65535, settings_.value("rigPort", 4532).toInt());

		connect(port_, &QSpinBox::valueChanged, this, [this]
		{
			verifiedHz_.reset();
		});

		auto *read = new QPushButton("Read frequency");
		auto *tune = new QPushButton("Tune and verify");

		rf->addRow(read, tune);
		auto *retryPtt = new QPushButton("Retry failed PTT OFF");
		rf->addRow(retryPtt);

		connect(retryPtt, &QPushButton::clicked, this, [this]
		{
			if (transmitter_.faulted())
			{
				transmitter_.retryUnkey();
				status_->setText("Retrying PTT OFF. Check the radio.");
			}
		});

		auto *rigStatus = new QLabel("Start Hamlib rigctld separately on this computer.");
		rigStatus->setWordWrap(true);
		rf->addRow(rigStatus);

		const auto request = [this, read, tune, rigStatus](bool tuneRequested)
		{
			if (daemon_.starting())
			{
				rigStatus->setText("Wait for rigctld to start.");
				return;
			}

			if (radio_ || transmitter_.busy() || (tuneRequested && sim_))
			{
				rigStatus->setText("Stop the active session before accessing the rig.");
				return;
			}

			const auto entered = dialFrequencyHz();

			if(tuneRequested && !entered)
			{
				rigStatus->setText("Enter a valid dial frequency on the Operation tab.");
				return;
			}

			const auto target = tuneRequested ? entered : std::nullopt;
			const auto port = port_->value();
			verifiedHz_.reset();
			settings_.setValue("rigPort", port);
			read->setEnabled(false);
			tune->setEnabled(false);
			rigStatus->setText("Waiting for rigctld...");
			rig_.request(quint16(port), target, [this, port, target, read, tune, rigStatus](qint64 hz, QString error)
			{
				read->setEnabled(true);
				tune->setEnabled(true);
				if (!error.isEmpty())
				{
					rigStatus->setText(error);
				}
				else if (port != port_->value())
				{
					rigStatus->setText("Rig port changed. Read the frequency again.");
				}
				else if (target && hz != *target)
				{
					rigStatus->setText(QString("Requested %1 Hz, but the rig reports %2 Hz.")
						.arg(*target)
						.arg(hz));
				}
				else
				{
					verifiedHz_ = hz;
					rigStatus->setText(QString("Rig frequency: %1 Hz").arg(hz));
				}
			});
		};

		connect(read, &QPushButton::clicked, this, [request]
		{
			request(false);
		});

		connect(tune, &QPushButton::clicked, this, [request]
		{
			request(true);
		});

		auto *program = new QLineEdit(settings_.value("daemon/program", "rigctld").toString());
		rf->addRow("rigctld executable", program);

		auto *model = new QSpinBox;
		spin(rf, "Hamlib model ID", model, 1, 999999, settings_.value("daemon/model", 1).toInt());
		model->setToolTip("Use rigctl -l to find your radio's model ID. ID 1 is Hamlib Dummy.");

		auto *serial = new QLineEdit(settings_.value("daemon/device").toString());
		serial->setPlaceholderText("Rig default (or specify erial port)");
		rf->addRow("Radio serial device", serial);

		auto *baud = new QComboBox;
		baud->addItems(
		{
			"Rig default",
			"1200",
			"2400",
			"4800",
			"9600",
			"19200",
			"38400",
			"57600",
			"115200",
			"230400"
		});
		baud->setCurrentIndex(std::max(0, baud->findText(settings_.value("daemon/baud").toString())));
		rf->addRow("Baud rate", baud);

		auto *config = new QLineEdit(settings_.value("daemon/serialConfig").toString());
		config->setPlaceholderText("Optional Hamlib settings, e.g. data_bits=8,stop_bits=1");
		rf->addRow("Serial configuration", config);
		auto *manage = new QPushButton("Start and test rigctld");
		manage->setObjectName(QStringLiteral("managedRigctld"));
		rf->addRow(manage);

		connect(manage, &QPushButton::clicked, this, [this, manage, program, model, serial, baud, config, rigStatus]
		{
			if (radio_ || transmitter_.busy() || rig_.busy())
			{
				rigStatus->setText("Stop the active radio session or wait for the current command.");
				return;
			}
			if (daemon_.starting())
			{
				rigStatus->setText("Wait for rigctld to finish starting.");
				return;
			}
			if (daemon_.active())
			{
				daemon_.stop();
				verifiedHz_.reset();
				manage->setText("Start and test rigctld");
				rigStatus->setText("Stopped the managed rigctld.");
				return;
			}

			const auto executable = program->text().trimmed();
			if (executable.isEmpty())
			{
				rigStatus->setText("Enter a rigctld executable name or path.");
				return;
			}
			const auto port = port_->value();
			settings_.setValue("rigPort", port);
			settings_.setValue("daemon/program", executable);
			settings_.setValue("daemon/model", model->value());
			settings_.setValue("daemon/device", serial->text().trimmed());
			settings_.setValue("daemon/baud", baud->currentText());
			settings_.setValue("daemon/serialConfig", config->text().trimmed());

			QStringList args{"-m", QString::number(model->value())};
			if (!serial->text().trimmed().isEmpty())
			{
				args << "-r" << serial->text().trimmed();
			}

			if (baud->currentIndex()>0)
			{
				args << "-s" << baud->currentText();
			}

			if (!config->text().trimmed().isEmpty())
			{
				args << "-C" << config->text().trimmed();
			}

			verifiedHz_.reset();
			manage->setEnabled(false);
			rigStatus->setText("Starting and testing Hamlib rigctld...");
			daemon_.start(executable, args, quint16(port), [this, manage, rigStatus, port](qint64 hz, QString error)
			{
				manage->setEnabled(true);
				if (!error.isEmpty())
				{
					rigStatus->setText(error);
					return;
				}
				manage->setText("Stop managed rigctld");

				if (port != port_->value())
				{
					rigStatus->setText("Managed rigctld is running on port " + QString::number(port) + ". Select that port to use it.");
					return;
				}

				verifiedHz_ = hz;
				rigStatus->setText(QString("Connected: rig reports %1 Hz.").arg(hz));
			},
			[this, manage, rigStatus](QString error)
			{
				verifiedHz_.reset();
				manage->setText("Start and test rigctld");
				rigStatus->setText(error);

				if (radio_)
				{
					stop();
					status_->setText(error);
				}
			});
		});

		connect(start_, &QPushButton::clicked, this, [this]
		{
			if(sim_)
			{
				stop();
			}
			else
			{
				role_->setCurrentIndex(1);
				begin();
			}
		});

		connect(stop_, &QPushButton::clicked, this, [this]
		{
			stop();
		});

		connect(receive_, &QPushButton::clicked, this, [this]
		{
			beginInput();
		});

		connect(radioStart_, &QPushButton::clicked, this, [this]
		{
			role_->setCurrentIndex(1);
			const auto target = dialFrequencyHz();
			if(!target)
			{
				status_->setText("Enter a valid dial frequency in kHz before connecting.");
				return;
			}
			status_->setText("Connecting: setting USB Packet mode and verifying the dial frequency...");
			rig_.requestPacket(quint16(port_->value()), target, [this](qint64 hz, QString error)
			{
				if(!error.isEmpty())
				{
					status_->setText(error);
					return;
				}
				verifiedHz_ = hz;
				beginInput(true);
			});
		});

		connect(reset_, &QPushButton::clicked, this, [this]
		{
			stop();
			clear();
			if (!transmitter_.busy())
			{
				status_->setText("Ready");
			}
		});

		connect(listen_, &QCheckBox::toggled, this, [this]
		{
			updateMonitor();
		});

		connect(pace_, &QSpinBox::valueChanged, this, [this]
		{
			updateMonitor();
		});

		connect(device_, &QComboBox::currentIndexChanged, this, [this]
		{
			updateMonitor();
		});

		connect(callCq_, &QPushButton::clicked, this, [this]
		{
			if(transmitter_.busy() || work_.valid())
			{
				status_->setText("Wait until the current transmission finishes before changing mode.");
				return;
			}
			const bool wasLive = bool(radio_);
			const int next = role_->currentIndex() == 0 ? 1 : 0;
			stop();
			role_->setCurrentIndex(next);
			if(wasLive)
			{
				beginInput(true, true);
			}
			else
			{
				begin({}, true);
			}
		});

		connect(cq_, &QTableWidget::cellDoubleClicked, this, [this](int row, int)
		{
			if ((!sim_ && !radio_) || !cq_->item(row, 0))
			{
				return;
			}

			const auto id = std::uint16_t(cq_->item(row, 0)->data(Qt::UserRole).toUInt());

			if(!id)
			{
				return;
			}

			pendingTarget_ = id;
			queuedCalls_.insert(cq_->item(row, 0)->text());

			if(role_->currentIndex() != 1)
			{
				const bool wasLive = bool(radio_);
				const auto wanted = id;
				const auto call = cq_->item(row, 0)->text();
				stop();

				role_->setCurrentIndex(1);
				if(wasLive)
				{
					beginInput(true, true);
				}
				else
				{
					begin({},true);
				}
				pendingTarget_ = wanted;
				selected_.push_back(wanted);
				queuedCalls_.insert(call);
			}
			else
			{
				if(std::find(selected_.begin(), selected_.end(), id)==selected_.end())
				{
					selected_.push_back(id);
				}
				status_->setText("S&P: added " + cq_->item(row, 0)->text() + " to the queue.");
			}
		});

		connect(queueSize_, qOverload<int>(&QSpinBox::valueChanged), this, [this](int value)
		{
			settings_.setValue("queueSize", value);
		});

		connect(webEnabled_, &QCheckBox::toggled, this, [this](bool checked)
		{
			settings_.setValue("web/enabled", checked);
			applyWebServer();
		});
		connect(webPort_, qOverload<int>(&QSpinBox::valueChanged), this, [this](int port)
		{
			settings_.setValue("web/port", port);
			applyWebServer();
		});

		remote_.setHandlers(
			[this] { return remoteState(); },
			[this] { return remoteWaterfallPng(); },
			[this] { return remoteWaterfallJpeg(); },
			[this](qint64 since) { return remoteRows(since); },
			[this](const QString &command, const QJsonValue &value) { return remoteCommand(command, value); });
		applyWebServer();

		updateControls();
		stop_->setEnabled(false);

		connect(&timer_, &QTimer::timeout, this, [this]
		{
			tick();
		});
		timer_.start(25);
	}

	void MainWindow::startSmokeTest()
	{
		callsign_->setText("N0DX");
		role_->setCurrentIndex(0);
		profile_->setCurrentIndex(0);
		pace_->setValue(2);
		begin(1942);
	}

	bool MainWindow::smokeTestPassed()
	{
		const auto roundTrips = [](Packet packet)
		{
			const auto encoded = encodeVariableCodeword(packet);
			std::vector<double> soft(encoded.size());
			for (std::size_t i=0; i < encoded.size(); ++i)
			{
				soft[i] = encoded[i] ? -30.0 : 30.0;
			}
			return decodeVariableCodeword(soft, packet.zeroPayloadBits) == packet;
		};

		const std::array<std::string_view,3> calls
		{
			"K1A",
			"W1AWXYZ",
			"ABCDEFGHIJKLMNOPQRS"
		};

		for (const auto call : calls)
		{
			const auto cq = Misc::cqPacket(call, 2, 1);
			const auto tx = Misc::callPacket(call, -8, 2, 1);

			if (!roundTrips(cq) || !roundTrips(tx) ||
				modulate(cq, Speed::fast, 1500, 0, .3).size() != std::size_t(frameSamples(Speed::fast, cq.zeroPayloadBits)) ||
				modulate(tx, Speed::fast, 1500, 0, .3).size() != std::size_t(frameSamples(Speed::fast, tx.zeroPayloadBits)))
			{
				return false;
			}

			Frame cqFrame
			{
				cq,
				Speed::fast,
				1500,
				0,
				1.0,
				cq.zeroPayloadBits,
				"",
				std::nullopt
			};

			Frame callFrame
			{
				tx,
				Speed::fast,
				1500,
				0,
				1.0,
				tx.zeroPayloadBits,
				"",
				std::nullopt
			};

			if (cqFrame.kind() != FrameType::cq ||
				callFrame.kind() != FrameType::call)
			{
				return false;
			}

			if (call.size() <= 7 &&
				(cqFrame.callsign() != std::string(call) ||
				callFrame.callsign() != std::string(call)))
			{
				return false;
			}

			if (call.size() > 7)
			{
				const auto parts = Misc::fragmentPackets(call);

				if (parts.size() != 3)
				{
					return false;
				}

				for (const auto &part : parts)
				{
					Frame fragment
					{
						part,
						Speed::fast,
						1500,
						0,
						1.0,
						part.zeroPayloadBits,
						"",
						std::nullopt
					};

					if (fragment.kind() != FrameType::fragment || !roundTrips(part))
					{
						return false;
					}
				}
			}
		}
		const auto grid = Misc::encodeLocator("JO59");
		if (!grid || Misc::decodeLocator(*grid) != "JO59")
		{
			return false;
		}
		for (const auto &plain : {Misc::cqPacket("K1A", 2, 1), Misc::callPacket("K1A", -8, 2, 1)})
		{
			const auto wire = Misc::withLocator(plain, *grid);
			const auto [logical, located] = Misc::splitLocator(wire);
			if (!roundTrips(wire) || logical != plain || located != grid)
			{
				return false;
			}
		}

		for (int z=0; z <= maxZeroPayloadBits; ++z)
		{
			if (frameSamples(Speed::fast, z) != (30 + transmittedBits(z)) * symbolSamples(Speed::fast))
			{
				return false;
			}
		}

		for (int row=0; row<events_->rowCount(); ++row)
		{
			if (events_->item(row,1)->text() == "CQ")
			{
				return true;
			}
		}
		return false;
	}
}

