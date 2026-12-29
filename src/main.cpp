#include <QApplication>

#include "MainWindow.h"

using namespace Brutus;

int main (int argc, char** argv)
{
	QApplication app(argc,argv);
	app.setOrganizationName("Brutus");

	const bool smoke = app.arguments().contains("--smoke");
	app.setApplicationName(smoke?"BrutusSmoke":"Brutus");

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
			const bool passed = window.smokeTestPassed();
			if (!passed)
			{
				qWarning("Simulator CQ or variable-format codec smoke checks failed.");
			}
			app.exit(passed ? 0 : 1);
		});
	}

	return app.exec();
}
