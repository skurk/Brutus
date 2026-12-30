#include <span>
#include <algorithm>
#include <cmath>
#include <deque>
#include <complex>
#include <numeric>
#include <QPainter>
#include <cstring>

#include "ModemSettings.h"
#include "Waterfall.h"

namespace Brutus
{
	Waterfall::Waterfall()
	{
		setMinimumHeight(160);
		clear();
	}

	void Waterfall::clear()
	{
		image_.fill(QColor(18,25,34));
		windowHz_ = windowWidth_ =0;
		update();
	}

	void Waterfall::setWindow(int hz, int width)
	{
		windowHz_ = std::clamp(hz,400,2900);
		windowWidth_ = std::max(0,width);
		update();
	}

	void Waterfall::append(std::span<const std::int16_t> pcm, int ownHz, int ownWidth)
	{
		if (pcm.size() < fftSize)
		{
			return;
		}
		std::array<std::complex<double>,fftSize> fft{};

		for (int i=0,j=0; i<fftSize; ++i)
		{
			const double w = .5-.5*std::cos(2*std::numbers::pi*i/(fftSize-1));
			fft[j] = w*pcm[pcm.size()-fftSize+i]/32768.;
			int bit = fftSize/2;
			for (; bit && (j&bit); bit>>=1)
			{
				j ^= bit;
			}
			j ^= bit;
		}

		for (int length=2;length<=fftSize;length*=2)
		{
			const auto step = std::polar(1.0,-2*std::numbers::pi/length);
			for (int a=0;a<fftSize;a+=length)
			{
				std::complex<double> phase{1};
				for (int k=0;k<length/2;++k)
				{
					const auto first = fft[a+k];
					const auto second = phase*fft[a+k+length/2];
					fft[a+k] = first+second;
					fft[a+k+length/2] = first-second;
					phase *= step;
				}
			}
		}

		for (int y=rows-1;y>0;--y)
		{
			std::copy_n(reinterpret_cast<const QRgb*>(image_.constScanLine(y-1)),columns,reinterpret_cast<QRgb*>(image_.scanLine(y)));
		}

		auto *row = reinterpret_cast<QRgb*>(image_.scanLine(0));

		std::vector<double> db(columns);
		for (int x=0;x<columns;++x)
		{
			const double hz = 300+2800.*x/(columns-1);
			db[x] = 20*std::log10(std::abs(fft[std::lround(hz*fftSize/sampleRate)])/(fftSize/4.)+1e-9);
		}

		// The median column is the noise floor, so the background stays dark at any input gain.
		auto sorted = db;
		std::nth_element(sorted.begin(),sorted.begin()+columns/2,sorted.end());
		const double floor = sorted[columns/2];

		for (int x=0;x<columns;++x)
		{
			const double hz = 300+2800.*x/(columns-1);
			const double p = std::clamp((db[x]-floor+12)/50,0.,1.);
			row[x] = ownHz && std::abs(hz-ownHz)<=std::max(6.,ownWidth/2.) ? qRgb(210,55,65) : qRgb(int(200*p*p),int(220*p),int(35+160*p*(1.-.6*p)));
		}

		const auto slot = (rowSerial_ % historyRows) * columns * 3;
		for (int x = 0; x < columns; ++x)
		{
			history_[slot + x * 3] = static_cast<char>(qRed(row[x]));
			history_[slot + x * 3 + 1] = static_cast<char>(qGreen(row[x]));
			history_[slot + x * 3 + 2] = static_cast<char>(qBlue(row[x]));
		}
		++rowSerial_;

		update();
	}

	Waterfall::Rows Waterfall::RowsSince(qint64 since) const
	{
		Rows result;
		result.latest = rowSerial_;
		result.columns = columns;
		result.rowCount = int(std::clamp<qint64>(rowSerial_ - since, 0, historyRows));
		result.rgb.resize(result.rowCount * columns * 3);
		for (int i = 0; i < result.rowCount; ++i)
		{
			const auto serial = rowSerial_ - result.rowCount + i;
			std::memcpy(result.rgb.data() + i * columns * 3, history_.constData() + (serial % historyRows) * columns * 3, columns * 3);
		}
		return result;
	}

	void Waterfall::paintEvent(QPaintEvent*)
	{
		QPainter p(this); p.fillRect(rect(),QColor(18,25,34));
		p.drawImage(QRect(0,20,width(),height()-20),image_);
		p.setPen(Qt::white);

		for (int hz=500;hz<=3000;hz+=500)
		{
			p.drawText(int((hz-300)*width()/2800.0)-12,15,QString::number(hz));
		}

		if (windowHz_ && windowWidth_)
		{
			const int low = std::clamp(windowHz_-windowWidth_/2,400,2900);
			const int high = std::clamp(windowHz_+windowWidth_/2,400,2900);
			p.setPen(QPen(QColor(49,190,230),2));

			for (const int hz:{low,high})
			{
				const int x = int((hz-300)*width()/2800.);
				p.drawLine(x,20,x,height()-1);
			}
			p.fillRect(int((low-300)*width()/2800.),18,int((high-low)*width()/2800.),3,QColor(49,190,230));
		}
	}
}

