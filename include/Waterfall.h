#pragma once

#include <QWidget>
#include <QByteArray>
#include <QImage>

namespace Brutus
{
	class Waterfall: public QWidget
	{
		public:
			struct Rows
			{
				qint64 latest = 0;
				int rowCount = 0;
				int columns = 0;
				QByteArray rgb;
			};
			Waterfall();
			void clear();
			void setWindow(int hz, int width);
			void append(std::span<const std::int16_t> pcm, int ownHz, int ownWidth);
			Rows RowsSince(qint64 since) const;
		protected:
			void paintEvent(QPaintEvent*) override;
		private:
			int columns = 450;
			int rows = 150;
			static constexpr int fftSize = 2048;
			QImage image_{columns, rows, QImage::Format_RGB32};
			int windowHz_{};
			int windowWidth_{};
			static constexpr int historyRows = 100;
			qint64 rowSerial_ = 0;
			QByteArray history_ = QByteArray(historyRows * columns * 3, '\0');
	};
}

