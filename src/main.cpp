#include <QApplication>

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
