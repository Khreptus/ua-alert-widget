#pragma once

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QMap>
#include <QPushButton>

// A regular top-level dialog. Parenting it to an Explorer child or a
// layer-shell surface can leave it behind other windows.
class Preferences : public QDialog {
public:
  QComboBox province, region, corner;
  QCheckBox targets{"Показувати повітряні цілі"};
  QCheckBox notify{"Сповіщати про зміну тривоги"};
  QCheckBox sound{"Звуковий сигнал при загрозі або тривозі"};
  QCheckBox startup{"Запускати після входу"};
  QDialogButtonBox buttons{QDialogButtonBox::Ok | QDialogButtonBox::Cancel};

  Preferences(QMap<QString, QStringList> areas, const QString &selected,
              const QStringList &corners) {
    setWindowTitle("UA Alert — Налаштування");
    setMinimumWidth(420);
    auto layout = new QFormLayout(this);
    layout->setContentsMargins(22, 20, 22, 20);
    layout->setVerticalSpacing(12);
    layout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    layout->addRow("Область", &province);
    layout->addRow("Район або місто", &region);
    layout->addRow("Розташування", &corner);
    layout->addRow(&targets);
    layout->addRow(&notify);
    layout->addRow(&sound);
    layout->addRow(&startup);
    layout->addRow(&buttons);
    buttons.button(QDialogButtonBox::Ok)->setText("Зберегти");
    buttons.button(QDialogButtonBox::Cancel)->setText("Скасувати");
    connect(&buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    corner.addItems(corners);
    QString initial;
    for (auto it = areas.begin(); it != areas.end(); ++it) {
      it.value().sort();
      if (it.value().contains(selected))
        initial = it.key();
    }
    connect(&province, &QComboBox::currentTextChanged, this,
            [this, areas](const QString &name) {
              region.clear();
              region.addItems(areas.value(name));
            });
    province.addItems(areas.keys());
    province.setCurrentText(initial);
    region.setCurrentText(selected);
  }
};
