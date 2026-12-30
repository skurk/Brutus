#include "MainWindow.h"

#include <QAbstractSpinBox>
#include <QBoxLayout>
#include <QBuffer>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>

namespace Brutus
{
	namespace
	{
		QWidget *panelPage(QTabWidget *tabs, const QString &panel)
		{
			QString title;
			if (panel == QStringLiteral("rig"))
			{
				title = QStringLiteral("Rig");
			}
			else if (panel == QStringLiteral("audio"))
			{
				title = QStringLiteral("Audio");
			}
			else if (panel == QStringLiteral("settings"))
			{
				title = QStringLiteral("Settings");
			}
			for (int i = 0; i < tabs->count(); ++i)
			{
				if (!title.isEmpty() && tabs->tabText(i) == title)
				{
					return tabs->widget(i);
				}
			}
			return nullptr;
		}

		bool spanningLabel(QLabel *label)
		{
			QWidget *parent = label->parentWidget();
			if (!parent)
			{
				return false;
			}
//			for (auto *form : parent->findChildren<QFormLayout *>())
//			{
//				int row = 0;
//				QFormLayout::ItemRole role = QFormLayout::LabelRole;
//				if (form->getWidgetPosition(label, &row, &role))
//				{
//					return role == QFormLayout::SpanningRole;
//				}
//			}
			return false;
		}

		bool exposed(QWidget *widget)
		{
			if (widget->objectName() == QStringLiteral("managedRigctld"))
			{
				return false;
			}
			if (auto *label = qobject_cast<QLabel *>(widget))
			{
				return spanningLabel(label);
			}
			const bool input = qobject_cast<QLineEdit *>(widget) || qobject_cast<QCheckBox *>(widget)
				|| qobject_cast<QComboBox *>(widget) || qobject_cast<QSpinBox *>(widget) || qobject_cast<QPushButton *>(widget);
			if (!input)
			{
				return false;
			}

			QWidget *parent = widget->parentWidget();
			return !(qobject_cast<QAbstractSpinBox *>(parent) || qobject_cast<QComboBox *>(parent));
		}

		QString caption(QWidget *widget)
		{
			QWidget *parent = widget->parentWidget();
			if (!parent)
			{
				return {};
			}
			for (auto *form : parent->findChildren<QFormLayout *>())
			{
				if (auto *label = qobject_cast<QLabel *>(form->labelForField(widget)))
				{
					return label->text();
				}
			}
			for (auto *box : parent->findChildren<QBoxLayout *>())
			{
				QWidget *previous = nullptr;
				for (int i = 0; i < box->count(); ++i)
				{
					QWidget *current = box->itemAt(i)->widget();
					if (current == widget)
					{
						if (auto *label = qobject_cast<QLabel *>(previous))
						{
							return label->text();
						}
						break;
					}
					if (current)
					{
						previous = current;
					}
				}
			}
			return {};
		}

		QString groupTitle(QWidget *widget)
		{
			for (QWidget *parent = widget->parentWidget(); parent; parent = parent->parentWidget())
			{
				if (auto *box = qobject_cast<QGroupBox *>(parent))
				{
					return box->title();
				}
			}
			return {};
		}

		QJsonObject remoteItem(const QString &id, QWidget *widget)
		{
			QJsonObject item;
			item.insert(QStringLiteral("id"), id);
			item.insert(QStringLiteral("group"), groupTitle(widget));
			item.insert(QStringLiteral("enabled"), widget->isEnabled() && !widget->isHidden());
			item.insert(QStringLiteral("readOnly"), false);

			if (auto *label = qobject_cast<QLabel *>(widget))
			{
				item.insert(QStringLiteral("kind"), QStringLiteral("label"));
				item.insert(QStringLiteral("label"), label->text());
				item.insert(QStringLiteral("value"), label->text());
			}
			else if (auto *check = qobject_cast<QCheckBox *>(widget))
			{
				item.insert(QStringLiteral("kind"), QStringLiteral("checkbox"));
				item.insert(QStringLiteral("label"), check->text());
				item.insert(QStringLiteral("value"), check->isChecked());
			}
			else if (auto *button = qobject_cast<QPushButton *>(widget))
			{
				item.insert(QStringLiteral("kind"), QStringLiteral("button"));
				item.insert(QStringLiteral("label"), button->text());
				item.insert(QStringLiteral("value"), QJsonValue());
			}
			else if (auto *combo = qobject_cast<QComboBox *>(widget))
			{
				QJsonArray options;
				for (int i = 0; i < combo->count(); ++i)
				{
					options.append(combo->itemText(i));
				}
				item.insert(QStringLiteral("kind"), QStringLiteral("choice"));
				item.insert(QStringLiteral("label"), caption(widget));
				item.insert(QStringLiteral("value"), combo->currentIndex());
				item.insert(QStringLiteral("options"), options);
			}
			else if (auto *spin = qobject_cast<QSpinBox *>(widget))
			{
				item.insert(QStringLiteral("kind"), QStringLiteral("number"));
				item.insert(QStringLiteral("label"), caption(widget));
				item.insert(QStringLiteral("value"), spin->value());
				item.insert(QStringLiteral("min"), spin->minimum());
				item.insert(QStringLiteral("max"), spin->maximum());
			}
			else if (auto *line = qobject_cast<QLineEdit *>(widget))
			{
				item.insert(QStringLiteral("kind"), QStringLiteral("text"));
				item.insert(QStringLiteral("label"), caption(widget));
				item.insert(QStringLiteral("value"), line->text());
				item.insert(QStringLiteral("readOnly"), line->isReadOnly());
			}
			return item;
		}

		std::vector<QWidget *> panelWidgets(QTabWidget *tabs, QCheckBox *listen, const QString &panel)
		{
			std::vector<QWidget *> widgets;
			QWidget *page = panelPage(tabs, panel);
			if (!page)
			{
				return widgets;
			}
			for (auto *widget : page->findChildren<QWidget *>())
			{
				if (exposed(widget))
				{
					widgets.push_back(widget);
				}
			}

			if (panel == QStringLiteral("audio"))
			{
				widgets.push_back(listen);
			}
			return widgets;
		}

		QWidget *itemWidget(QTabWidget *tabs, QCheckBox *listen, const QString &id)
		{
			const auto parts = id.split(QLatin1Char('/'));
			if (parts.size() != 2)
			{
				return nullptr;
			}
			bool ok = false;
			const int index = parts[1].toInt(&ok);
			const auto widgets = panelWidgets(tabs, listen, parts[0]);
			if (!ok || index < 0 || index >= int(widgets.size()))
			{
				return nullptr;
			}
			return widgets[index];
		}
	}

	QJsonObject MainWindow::remotePanel(const QString &panel)
	{
		QJsonArray items;
		const auto widgets = panelWidgets(tabs_, listen_, panel);
		for (int i = 0; i < int(widgets.size()); ++i)
		{
			items.append(remoteItem(panel + QStringLiteral("/") + QString::number(i), widgets[i]));
		}
		QJsonObject object;
		object.insert(QStringLiteral("items"), items);
		return object;
	}

	QJsonObject MainWindow::remoteLog()
	{
		QJsonArray columns;
		for (int c = 0; c < log_->columnCount(); ++c)
		{
			columns.append(log_->model()->headerData(c, Qt::Horizontal).toString());
		}
		QJsonArray rows;
		for (int r = 0; r < log_->rowCount(); ++r)
		{
			QJsonArray cells;
			for (int c = 0; c < log_->columnCount(); ++c)
			{
				const auto *cell = log_->item(r, c);
				cells.append(cell ? cell->text() : QString());
			}
			QJsonObject row;
			row.insert(QStringLiteral("cells"), cells);
			rows.append(row);
		}
		QJsonObject object;
		object.insert(QStringLiteral("columns"), columns);
		object.insert(QStringLiteral("rows"), rows);
		return object;
	}

	RemoteWebServer::CommandResult MainWindow::remoteSet(const QJsonObject &request)
	{
		auto *widget = itemWidget(tabs_, listen_, request.value(QStringLiteral("id")).toString());
		if (!widget)
		{
			return {false, QStringLiteral("Unknown item.")};
		}
		if (!widget->isEnabled() || widget->isHidden())
		{
			return {false, status_->text()};
		}
		const auto value = request.value(QStringLiteral("value"));

		if (auto *line = qobject_cast<QLineEdit *>(widget))
		{
			if (line->isReadOnly())
			{
				return {false, status_->text()};
			}
			if (!value.isString() && !value.isDouble())
			{
				return {false, QStringLiteral("Text items need a string value.")};
			}
			const auto text = value.isString() ? value.toString() : QString::number(value.toDouble());
			// Same steps as typing the text and pressing Enter in the field.
			line->setText(text);
			emit line->textEdited(text);
			emit line->editingFinished();
		}
		else if (auto *check = qobject_cast<QCheckBox *>(widget))
		{
			if (!value.isBool())
			{
				return {false, QStringLiteral("Checkbox items need true or false.")};
			}
			check->setChecked(value.toBool());
		}
		else if (auto *combo = qobject_cast<QComboBox *>(widget))
		{
			const int index = value.toInt(-1);
			if (!value.isDouble() || index < 0 || index >= combo->count())
			{
				return {false, QStringLiteral("Choose one of the listed options.")};
			}
			combo->setCurrentIndex(index);
		}
		else if (auto *spin = qobject_cast<QSpinBox *>(widget))
		{
			const int number = value.toInt(spin->minimum() - 1);
			if (!value.isDouble() || number < spin->minimum() || number > spin->maximum())
			{
				return {false, QStringLiteral("Value is outside the allowed range.")};
			}
			spin->setValue(number);
		}
		else
		{
			return {false, QStringLiteral("This item cannot be set.")};
		}
		return {true, status_->text()};
	}

	RemoteWebServer::CommandResult MainWindow::remoteClick(const QJsonObject &request)
	{
		auto *button = qobject_cast<QPushButton *>(itemWidget(tabs_, listen_, request.value(QStringLiteral("id")).toString()));
		if (!button)
		{
			return {false, QStringLiteral("Unknown button.")};
		}
		if (!button->isEnabled() || button->isHidden())
		{
			return {false, status_->text()};
		}
		button->click();
		return {true, status_->text()};
	}

	RemoteWebServer::RowBatch MainWindow::remoteRows(qint64 since)
	{
		const auto rows = waterfall_->RowsSince(since);
		RemoteWebServer::RowBatch batch;
		batch.latest = rows.latest;
		batch.count = rows.rowCount;
		batch.bins = rows.columns;
		batch.rgb = rows.rgb;
		return batch;
	}

	QByteArray MainWindow::remoteWaterfallJpeg()
	{
		QByteArray jpeg;
		QBuffer buffer(&jpeg);
		buffer.open(QIODevice::WriteOnly);
		waterfall_->grab().toImage().save(&buffer, "JPEG", 80);
		return jpeg;
	}
}
