#include <QTemporaryDir>
#include <QTest>

int main(int argc, char **argv) {
  QApplication app(argc, argv);
  QTemporaryDir dir;
  if (!dir.isValid())
    return 1;
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
  app.setOrganizationName("UAAlertTests");
  app.setApplicationName("Settings");
  for (int pass = 0; pass < 3; pass++) {
    Widget widget(false);
    if (!widget.checkKharkiv() || !widget.checkNikopol())
      return 4;
    auto gear = widget.findChild<QToolButton *>("preferences");
    if (!gear || !gear->isVisible())
      return 2;
    bool checked = false;
    QTimer::singleShot(30, &widget, [&] {
      auto dialog = dynamic_cast<Preferences *>(app.activeModalWidget());
      if (!dialog)
        qFatal("Missing settings dialog");
      if (!pass) {
        dialog->province.setCurrentText("Полтавська область");
        dialog->region.setCurrentText("Полтавський район");
        dialog->corner.setCurrentIndex(2);
        for (auto box : {&dialog->targets, &dialog->notify, &dialog->sound})
          QTest::mouseClick(box, Qt::LeftButton, Qt::NoModifier,
                            QPoint(9, box->height() / 2));
      }
      checked = dialog->region.currentText() == "Полтавський район" &&
                dialog->corner.currentIndex() == 2 &&
                !dialog->targets.isChecked() && !dialog->notify.isChecked() &&
                dialog->sound.isChecked();
      if (pass == 1)
        dialog->sound.setChecked(false);
      QTest::mouseClick(dialog->buttons.button(pass ? QDialogButtonBox::Cancel
                                                    : QDialogButtonBox::Ok),
                        Qt::LeftButton);
    });
    QTest::mouseClick(gear, Qt::LeftButton);
    if (!checked)
      return 3;
  }
  return 0;
}
