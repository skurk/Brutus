#pragma once

#include <QWidget>
#include <QImage>

namespace Brutus
{
	class Waterfall: public QWidget
	{
		public:
			Waterfall();
			void clear();
			void setWindow(int hz, int width);
			void append(std::span<const std::int16_t> pcm, int ownHz, int ownWidth);
		protected:
			void paintEvent(QPaintEvent*) override;
		private:
			int columns = 450;
			int rows = 150;
			static constexpr int fftSize = 2048;
			QImage image_{columns, rows, QImage::Format_RGB32};
			int windowHz_{};
			int windowWidth_{};
	};
}

