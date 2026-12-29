#pragma once
#include "playback.h"
#include <QHostAddress>

namespace mobile {
bool secureWindow();
QHostAddress wifiAddress();
bool readPhoto(const QString &path, media::Source &source);
}
