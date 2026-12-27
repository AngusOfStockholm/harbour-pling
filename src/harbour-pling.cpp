/*
CORE RULE:
Every piece of logic has one clear owner. No duplication.

LAYERS:
- UI: Presentation only
- App: Orchestration / Coordination
- Logic: Business rules / Calculations
- Integration: Device / SFOS APIs (Sailjail compliant)
- Persistence: Storage / Serialization

RULES:
- Simplicity: Prefer explicit, readable code over abstractions
- Stability: Preserve behavior; modify over rewrite; no silent failures
- Platform: Design for failure/limits; background tasks are unreliable
- IDE: New files must be added in a project-aware, build-aware way (Qt Creator)

MANDATORY DRY-RUN (Pre-Code):
- Visibility: Seen (pasted) vs Inferred (not seen)
- Size: Micro / Scoped / Structural
- Placement: File path + exact anchor point
- Layers: Affected layer(s)

FILE & CONTEXT RULE:
- Always name the file when referring to code
- No floating code — all code must have explicit placement
- Provide enough surrounding context to make changes unambiguous
- If code is not pasted, it is not known — do not assume or invent structure
- If unsure, ask instead of guessing
*/


#ifdef QT_QML_DEBUG
#include <QtQuick>
#endif

#include <QGuiApplication>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickView>
#include <QScopedPointer>
#include <QTimer>

#include <sailfishapp.h>

#include "chatchecker.h"
#include "d2dsource.h"
#include "notificationactivation.h"
#include "pollingcoordinator.h"

int main(int argc, char *argv[])
{
    QScopedPointer<QGuiApplication> app(SailfishApp::application(argc, argv));
    const bool dbusLaunch = app->arguments().contains("--notification");
    NotificationActivation activation;
    const auto startup = activation.registerReceiver();
    if (startup == NotificationActivation::Forwarded)
        return 0;
    if (dbusLaunch && startup == NotificationActivation::Unavailable)
        return 1;

    ChatChecker chatChecker;
    D2DSource d2dSource;
    PollingCoordinator pollingCoordinator(&chatChecker, &d2dSource);
    QScopedPointer<QQuickView> view(SailfishApp::createView());
    view->rootContext()->setContextProperty("chatChecker", &chatChecker);
    view->rootContext()->setContextProperty("d2dSource", &d2dSource);
    view->rootContext()->setContextProperty("notificationActivation", &activation);
    view->rootContext()->setContextProperty("pollingCoordinator", &pollingCoordinator);

    view->setSource(SailfishApp::pathToMainQml());
    if (view->status() == QQuickView::Error)
        return 1;
    bool started = false;
    const auto start = [&]() {
        if (started)
            return;
        started = true;
        view->show();
        pollingCoordinator.startSession();
    };
    const auto foreground = [&]() {
        start();
        if (!QMetaObject::invokeMethod(view->rootObject(), "activate"))
            view->requestActivate();
    };
    QObject::connect(&activation, &NotificationActivation::foregroundRequested,
                     view.data(), foreground);

    // The D-Bus call may arrive during QML startup. Leave a cold launch hidden
    // until the destination is known, and let an unused activation expire.
    if (activation.activationRequested()) {
        foreground();
    } else if (!dbusLaunch) {
        start();
    } else {
        QTimer::singleShot(15000, view.data(), [&started]() {
            if (!started)
                QCoreApplication::quit();
        });
    }

    return app->exec();
}
