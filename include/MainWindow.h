#pragma once

#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QString>
#include <QTimer>
#include <QDateTime>
#include <QComboBox>
#include <QElapsedTimer>
#include <QTableWidget>
#include <QFormLayout>
#include <QSettings>
#include <QMainWindow>
#include <QStringList>
#include <QCloseEvent>
#include <QSpinBox>
#include <QString>
#include <QTabWidget>
#include <QEvent>

#include <future>
#include <unordered_set>

#include "SimulatorSettings.h"
#include "SimulationStatus.h"
#include "WorkPreference.h"
#include "Waterfall.h"
#include "Monitor.h"
#include "OnAir.h"
#include "AudioInput.h"
#include "RigControl.h"
#include "RigDaemon.h"
#include "Transmitter.h"
#include "Simulator.h"
#include "ADIF.h"
#include "RemoteWebServer.h"

namespace Brutus
{
	class MainWindow: public QMainWindow
	{
		protected:
			void closeEvent(QCloseEvent* event);
		public:
			MainWindow();
			void startSmokeTest();
			bool smokeTestPassed();
		private:
			static void setupTable(QTableWidget* table,QStringList labels);
			static void spin(QFormLayout* layout,const QString &name,QSpinBox *box,int lo,int hi,int value);
			static void line(QTableWidget* t, const QStringList &values);
			void updateMonitor();
			WorkPreference callerPreference();
			std::optional<SimulationSettings> sessionSettings();
			bool flushLog();
			bool sessionActive();
			void updateControls();
			void begin(std::optional<unsigned> seed, bool preserve);
			std::optional<qint64> dialFrequencyHz(bool *valid);
			void beginInput(bool radio, bool preserve);
			void stop();
			void clear();
			void showStep(const SimulationStatus &s);
			static QString formatDuration(const qint64 milliseconds);
			void tick();
			void appendLogRow(const ADIFContact &contact);
			void loadLogRows();
			void reloadLog();
			std::set<int> selectedLogIndexes() const;
			void exportAllLog();
			void exportSelectedLog();
			void clearLog();
			void deleteSelectedQsos();
			void showLogMenu(const QPoint &pos);
			void refitLogColumns();
			static QString logPath();
			bool eventFilter(QObject *watched, QEvent *event) override;
			void applyWebServer();
			QJsonObject remoteState();
			QByteArray remoteWaterfallPng();
			RemoteWebServer::CommandResult remoteCommand(const QString &command, const QJsonValue &value);
			QJsonObject remotePanel(const QString &panel);
			QJsonObject remoteLog();
			QByteArray remoteWaterfallJpeg();
			RemoteWebServer::RowBatch remoteRows(qint64 since);
			RemoteWebServer::CommandResult remoteSet(const QJsonObject &request);
			RemoteWebServer::CommandResult remoteClick(const QJsonObject &request);

			QString operator_;
			QString logError_;
			QSettings settings_;
			QTimer timer_;
			QElapsedTimer clock_;
			QLineEdit *callsign_ = new QLineEdit, *locator_=new QLineEdit, *dial_=new QLineEdit;
			QDateTime sessionStarted_;
			QTabWidget *tabs_ = nullptr;
			QWidget *logPage_ = nullptr;

			QComboBox *role_ = new QComboBox;
			QComboBox *profile_ = new QComboBox;
			QComboBox *preferred_ = new QComboBox;
			QComboBox *device_ = new QComboBox;
			QComboBox *preset_ = new QComboBox;
			QComboBox *inputDevice_ = new QComboBox;
			QComboBox *txDevice_ = new QComboBox;

			QSpinBox *callers_ = new QSpinBox;
			QSpinBox *qrm_ = new QSpinBox;
			QSpinBox *qrn_ = new QSpinBox;
			QSpinBox *qsb_ = new QSpinBox;
			QSpinBox *band_ = new QSpinBox;
			QSpinBox *queueSize_ = new QSpinBox;
			QSpinBox *retries_ = new QSpinBox;
			QSpinBox *pace_ = new QSpinBox;
			QSpinBox *invitationSeconds_ = new QSpinBox;
			QSpinBox *port_ = new QSpinBox;
			QSpinBox *webPort_ = new QSpinBox;

			QCheckBox *listen_ = new QCheckBox("Enable audio monitor"); 
			QCheckBox *workDupes_ = new QCheckBox("Allow dupes to be worked");
			QCheckBox *simultaneous_ = new QCheckBox("Multi-transmit (within 500 Hz)");
			QCheckBox *useLocators_ = new QCheckBox("Require locator in exchange");
			QCheckBox *simulatedNoise_ = new QCheckBox("Simulated RF noise (QRM, QRN, QSB)");
			QCheckBox *dynamicSpeed_ = new QCheckBox("Adjust speed/mode when needed");
			QCheckBox *webEnabled_ = new QCheckBox("Enable web server for remote control");

			QPushButton *callCq_ = new QPushButton("Call CQ");
			QPushButton *start_ = new QPushButton("Start simulator");
			QPushButton *receive_ = new QPushButton("Monitor input");
			QPushButton *stop_ = new QPushButton("Stop");
			QPushButton *reset_ = new QPushButton("Reset");
			QPushButton *radioStart_ = new QPushButton("Connect radio");

			QLabel *metrics_ = new QLabel;
			QLabel *status_ = new QLabel("Ready");
			QLabel *elapsed_ = new QLabel("Elapsed: 00:00:00");
			QLabel *sessionState_ = new QLabel("Simulator idle");

			QTableWidget *cq_ = new QTableWidget;
			QTableWidget *qso_ = new QTableWidget;
			QTableWidget *events_ = new QTableWidget;
			QTableWidget *log_ = new QTableWidget;
			QPushButton *exportSelected_ = new QPushButton("Export selected");

			QList<QAudioDevice> devices_;
			QList<QAudioDevice> inputDevices_;

			QElapsedTimer captureWatch_;

			Waterfall *waterfall_ = new Waterfall;

			AudioInput input_;
			Monitor playback_;
			RigControl rig_;
			RigDaemon daemon_;
			Transmitter transmitter_;
			std::unique_ptr<OnAirSession> radio_;
			RemoteWebServer remote_;

			std::optional<qint64> verifiedHz_;
			qint64 sessionHz_{14077000};

			std::map<QString,QDateTime> contacts_;

			std::unordered_map<QString,std::uint64_t> rowGeneration_;
			std::unordered_map<QString,std::uint16_t> invitationIds_;
			std::unordered_set<QString> queuedCalls_;

			std::uint64_t nextGeneration_{};
			std::deque<ADIFContact> logPending_;
			std::vector<ADIFContact> logContacts_;
			std::vector<Update> pendingCompletion_;


			std::int64_t captureSamples_{};
			std::shared_ptr<Simulator> sim_;
			std::shared_ptr<Receiver> live_;
			std::vector<std::int16_t> inputPending_;
			std::int64_t receivedSamples_{};

			int liveFrames_{};

			std::future<SimulationStatus> work_;
			std::vector<std::uint16_t> selected_;
			std::optional<std::uint16_t> pendingTarget_;
			std::vector<std::int16_t> reserve_;

			double current_ = 0;
			double debt_ = 0;

			bool monitorRunning_ = false;

			std::string_view activities[14]
			{
				"Queued",
				"Report",
				"Waiting for 73",
				"Complete",
				"Not confirmed",
				"Round ended",
				"Calling",
				"Missed",
				"Sending 73",
				"Resent; waiting for 73",
				"Resend confirmed",
				"Own CQ",
				"Queued to work",
				"CQ received; ready to call"
			};


	};
}



