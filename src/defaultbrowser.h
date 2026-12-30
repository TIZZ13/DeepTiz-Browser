#pragma once
#include <QVariantMap>
namespace dt {
bool isDefaultBrowser();
QString windowsEdition();
bool supportsTargetedDefaultPage();
QVariantMap setDefaultBrowser();
}
