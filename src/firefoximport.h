#pragma once

#include <QString>

class QWebEngineProfile;

namespace FirefoxImport {

struct Result {
    int imported = 0;
    int skipped = 0;
    QString source;
};

// Imports only Google / Yandex cookies from the local Firefox profile into the
// given Chromium profile. Data never leaves this machine.
Result importSearchCookies(QWebEngineProfile* profile);

} // namespace FirefoxImport
