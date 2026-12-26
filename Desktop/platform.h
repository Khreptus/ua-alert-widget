#pragma once
class QWidget;
void chooseBackend();
void prepareWidget(QWidget &widget);
void pinWidget(QWidget &widget, int corner);
bool autoStartEnabled();
bool setAutoStart(bool enabled);
