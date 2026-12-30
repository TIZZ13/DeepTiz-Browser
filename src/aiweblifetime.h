#pragma once

#include <QObject>

namespace dt {

// QWebEngineProfile must outlive every QWebEnginePage using it.  Detach
// dedicated AI or extension background objects from their owner before deferred
// deletion so owner shutdown cannot destroy the profile first. Never pass a shared browsing profile.
inline void retireAiWebContext(QObject* page, QObject* profile)
{
    if (page) page->setParent(nullptr);
    if (profile) profile->setParent(nullptr);
    if (page) {
        if (profile) {
            QObject::connect(page, &QObject::destroyed, profile, [profile]() {
                profile->deleteLater();
            });
        }
        page->deleteLater();
    } else if (profile) {
        profile->deleteLater();
    }
}

} // namespace dt
