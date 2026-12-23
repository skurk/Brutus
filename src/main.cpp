#include <QApplication>
#include <QCloseEvent>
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
#include <QSettings>
#include <QSpinBox>
#include <QSplitter>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <deque>
#include <future>
#include <map>
#include <numbers>
#include <random>
#include <unordered_map>
#include <unordered_set>

#include "Exchange.h"
#include "SimulationStatus.h"
#include "OnAir.h"
#include "ADIF.h"
#include "AudioInput.h"
#include "RigControl.h"
#include "RigDaemon.h"
#include "Transmitter.h"
#include "Simulator.h"
#include "MainWindow.h"

using namespace Brutus;


int main (int argc, char** argv)
{
	QApplication app(argc,argv);
	app.setOrganizationName("Brutus");

	const bool smoke = app.arguments().contains("--smoke");
	app.setApplicationName(smoke?"BrutusQtSmoke":"BrutusQt");

	MainWindow window;
	window.show();

	if (smoke)
	{
		QTimer::singleShot(0,&window,[&window]
		{
			window.startSmokeTest();
		});

		QTimer::singleShot(4500,&app,[&]
		{
			if (!window.smokeTestPassed())
			{
				qWarning("Simulator did not display a decoded CQ.");
				app.exit(window.smokeTestPassed()?0:1);
			}
		});
	}

	return app.exec();
}
