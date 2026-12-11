// FormFactor.qml: the convergent shell's size-class singleton, plus
// source-level contract scans proving the shell is actually wired to it.
//
// The singleton half is real behaviour — the engine instantiates the real
// singleton from the real "MatrixClient" module and the breakpoints are
// exercised across the class boundaries.
//
// The scan half follows the idiom tests/ThemeTokensTest.cpp and
// tests/StormBandQmlTest.cpp already use: assert against the checked-in
// source. It is here because the thing most likely to break single-column
// mode is not the arithmetic, it is somebody editing MainScreen.qml's
// SplitView and dropping a `visible` binding — which no offscreen test on a
// desktop-sized window would ever notice.
#include <QtTest/QtTest>

#include <QFile>
#include <QJSEngine>
#include <QQmlApplicationEngine>
#include <QQmlEngine>
#include <QString>

namespace {

QString readQml(const QString &name)
{
    QFile file(QStringLiteral(QML_DIR) + QLatin1Char('/') + name);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    return QString::fromUtf8(file.readAll());
}

} // namespace

class FormFactorQmlTest : public QObject
{
    Q_OBJECT

private:
    QQmlApplicationEngine m_engine;
    QObject *m_formFactor = nullptr;

    void setWidth(qreal w)
    {
        QVERIFY(m_formFactor);
        m_formFactor->setProperty("windowWidth", w);
    }

    bool boolProp(const char *name) const
    {
        return m_formFactor->property(name).toBool();
    }

private slots:
    void initTestCase()
    {
        m_formFactor = m_engine.singletonInstance<QObject *>(
            QStringLiteral("MatrixClient"), QStringLiteral("FormFactor"));
        QVERIFY2(m_formFactor,
                 "FormFactor singleton is not registered in the MatrixClient "
                 "module — check QT_QML_SINGLETON_TYPE in CMakeLists.txt");
    }

    // Unbound (width 0) must resolve to the existing desktop layout, not to
    // a phone. A binding that has not run yet must never collapse the shell.
    void defaultsToTheDesktopLayout()
    {
        setWidth(0);
        QCOMPARE(m_formFactor->property("columns").toInt(), 3);
        QVERIFY(!boolProp("compact"));
        QVERIFY(!boolProp("medium"));
        QVERIFY(!boolProp("expanded"));
    }

    void classesAreExclusiveAndOrdered_data()
    {
        QTest::addColumn<qreal>("width");
        QTest::addColumn<QString>("expected");
        QTest::addColumn<int>("columns");

        QTest::newRow("phone portrait")    << qreal(360)  << "compact"  << 1;
        QTest::newRow("just below break")  << qreal(599)  << "compact"  << 1;
        QTest::newRow("at compact break")  << qreal(600)  << "medium"   << 2;
        QTest::newRow("tablet")            << qreal(800)  << "medium"   << 2;
        QTest::newRow("just below wide")   << qreal(999)  << "medium"   << 2;
        QTest::newRow("at wide break")     << qreal(1000) << "expanded" << 3;
        QTest::newRow("desktop default")   << qreal(1100) << "expanded" << 3;
    }

    void classesAreExclusiveAndOrdered()
    {
        QFETCH(qreal, width);
        QFETCH(QString, expected);
        QFETCH(int, columns);

        setWidth(width);
        QCOMPARE(boolProp("compact"), expected == QLatin1String("compact"));
        QCOMPARE(boolProp("medium"), expected == QLatin1String("medium"));
        QCOMPARE(boolProp("expanded"), expected == QLatin1String("expanded"));
        QCOMPARE(m_formFactor->property("columns").toInt(), columns);

        // Exactly one class, always.
        const int active = int(boolProp("compact")) + int(boolProp("medium"))
                           + int(boolProp("expanded"));
        QCOMPARE(active, 1);
    }

    // touch() must be identity on a pointer-driven window, so adopting it in
    // a delegate cannot change desktop metrics.
    void touchTargetsGrowOnlyWhenCompact()
    {
        QVariant out;
        setWidth(1100);
        QVERIFY(QMetaObject::invokeMethod(m_formFactor, "touch",
                                          Q_RETURN_ARG(QVariant, out),
                                          Q_ARG(QVariant, 34)));
        QCOMPARE(out.toInt(), 34);

        setWidth(360);
        QVERIFY(QMetaObject::invokeMethod(m_formFactor, "touch",
                                          Q_RETURN_ARG(QVariant, out),
                                          Q_ARG(QVariant, 34)));
        QCOMPARE(out.toInt(), 44);

        // Already large enough: never shrunk.
        QVERIFY(QMetaObject::invokeMethod(m_formFactor, "touch",
                                          Q_RETURN_ARG(QVariant, out),
                                          Q_ARG(QVariant, 60)));
        QCOMPARE(out.toInt(), 60);
    }

    // ── Source contracts ─────────────────────────────────────────────────

    void windowFeedsTheSingleton()
    {
        const QString src = readQml(QStringLiteral("Main.qml"));
        QVERIFY(!src.isEmpty());
        QVERIFY2(src.contains(QStringLiteral("target: FormFactor")),
                 "Main.qml must push its geometry into FormFactor; nothing "
                 "else knows the window size");
        QVERIFY(src.contains(QStringLiteral("property: \"windowWidth\"")));
        QVERIFY2(src.contains(QStringLiteral("minimumWidth: 360")),
                 "the window floor must allow a compact-width window, "
                 "otherwise single-column mode is unreachable on desktop");
    }

    // The composer sits at the bottom of the window, which is where a phone
    // keyboard appears. Without an inset you type into a field you cannot
    // see.
    void contentRootsClearTheOnScreenKeyboard()
    {
        const QString src = readQml(QStringLiteral("Main.qml"));
        QVERIFY(!src.isEmpty());
        QVERIFY(src.contains(QStringLiteral("Qt.inputMethod.keyboardRectangle")));
        QVERIFY2(src.count(QStringLiteral("anchors.bottomMargin: window.keyboardInset")) >= 2,
                 "both content roots (chat shell and Settings) must inset for "
                 "the keyboard, or one of them types underneath it");
    }

    // The keyboard rectangle arrives in logical pixels on one platform and
    // device pixels on another (Lomiri's Maliit under a scaled Qt 6), and
    // some compositors shrink the window instead. One window, 400x800
    // logical at dpr 3, keyboard covering its bottom 300.
    void theKeyboardInsetReadsEitherUnit()
    {
        QString src = readQml(QStringLiteral("KeyboardInset.js"));
        QVERIFY(!src.isEmpty());
        src.remove(QStringLiteral(".pragma library"));
        QJSEngine js;
        QVERIFY(!js.evaluate(src).isError());
        const auto overlap = [&js](bool visible, double y, double h,
                                   double window, double resting,
                                   double screen, double dpr) {
            QJSValue rect = js.newObject();
            rect.setProperty(QStringLiteral("x"), 0);
            rect.setProperty(QStringLiteral("y"), y);
            rect.setProperty(QStringLiteral("width"), 400);
            rect.setProperty(QStringLiteral("height"), h);
            const QJSValue r = js.globalObject().property(QStringLiteral("overlap"))
                .call({visible, rect, window, resting, screen, dpr});
            return r.toNumber();
        };
        // Logical window coordinates.
        QCOMPARE(overlap(true, 500, 300, 800, 800, 800, 3), 300.0);
        // Device pixels: the regression, which used to give 0.
        QCOMPARE(overlap(true, 1500, 900, 800, 800, 800, 3), 300.0);
        // Screen coordinates under a 40px panel: the window is 760 tall.
        QCOMPARE(overlap(true, 500, 300, 760, 760, 800, 1), 300.0);
        QCOMPARE(overlap(true, 1500, 900, 760, 760, 800, 3), 300.0);
        // The compositor shrank the window: nothing is covered.
        QCOMPARE(overlap(true, 500, 300, 500, 800, 800, 3), 0.0);
        // Hidden, or no geometry.
        QCOMPARE(overlap(false, 500, 300, 800, 800, 800, 3), 0.0);
        QCOMPARE(overlap(true, 0, 0, 800, 800, 800, 3), 0.0);
        // A unit nothing explains cannot push the UI off the top.
        QVERIFY(overlap(true, 0, 790, 800, 800, 800, 1) <= 600.0);
    }

    void shellPanesAreSizeClassAware()
    {
        const QString src = readQml(QStringLiteral("MainScreen.qml"));
        QVERIFY(!src.isEmpty());

        // All three panes gate on the size class. Without this the compact
        // layout silently reverts to three clipped columns.
        QVERIFY2(src.count(QStringLiteral("shellRoot.singleColumn")) >= 3,
                 "every shell pane must gate on the size class");
        QVERIFY(src.contains(QStringLiteral("shellRoot.compactPage === \"rooms\"")));
        QVERIFY(src.contains(QStringLiteral("shellRoot.compactPage === \"timeline\"")));

        // Forward navigation is driven by the room selection, not by the
        // room list, so every entry point (quick switcher, notification
        // click) reaches the timeline page too.
        QVERIFY2(src.contains(QStringLiteral("onCurrentRoomIdChanged")),
                 "single-column forward navigation must key on the selected "
                 "room, not on a room-list click");
        QVERIFY(src.contains(QStringLiteral("function goBack()")));
        QVERIFY(src.contains(QStringLiteral("onBackRequested")));
    }

    // Every icon control in the app inherits its size from IconButton, so
    // this one line is what makes the whole UI finger-sized. If it reverts,
    // compact mode regresses everywhere at once and nothing else notices.
    void iconButtonsAreTouchSized()
    {
        const QString src = readQml(QStringLiteral("IconButton.qml"));
        QVERIFY(!src.isEmpty());
        // The 0.7.5 design system replaced the fixed 34px box with per-size
        // metrics; the contract is that whatever box is chosen goes through
        // FormFactor.touch(), not that the box is 34.
        QVERIFY2(src.contains(QStringLiteral("FormFactor.touch(_metrics.box)")),
                 "IconButton must route its implicit size through "
                 "FormFactor.touch, or no control grows for touch");
    }

    // Touch has no right button. Without a long-press route the context menu
    // is simply unreachable on a phone — every message action behind it
    // included.
    void messagesReachTheContextMenuWithoutARightButton()
    {
        const QString src = readQml(QStringLiteral("MessageDelegate.qml"));
        QVERIFY(!src.isEmpty());

        const int longPress = src.indexOf(QStringLiteral("onLongPressed"));
        QVERIFY2(longPress >= 0,
                 "MessageDelegate needs a long-press path to the context "
                 "menu; right-click is pointer-only");
        QVERIFY2(src.mid(longPress, 240)
                     .contains(QStringLiteral("openContextMenu")),
                 "the long press must open the context menu");

        // The pointer route stays. A touch affordance that replaced
        // right-click would be a desktop regression.
        QVERIFY(src.contains(QStringLiteral("acceptedButtons: Qt.RightButton")));
    }

    // The pickers are anchored, resizable popovers — a pointer idiom end to
    // end. At compact width they must become bottom sheets instead, which
    // means ignoring the anchor rather than shrinking against it.
    void anchoredPopupsBecomeSheetsWhenCompact()
    {
        const QString src = readQml(QStringLiteral("AnchoredPopup.qml"));
        QVERIFY(!src.isEmpty());
        QVERIFY(src.contains(QStringLiteral("property bool sheetMode")));
        QVERIFY2(src.contains(QStringLiteral("FormFactor.compact")),
                 "sheet mode must default from the size class");

        // The anchored placement bindings must stand down in sheet mode, or
        // they fight the bottom-edge bindings for x and y.
        QCOMPARE(src.count(QStringLiteral(
                     "when: root.anchorItem !== null && !root.sheetMode")), 2);
        QCOMPARE(src.count(QStringLiteral("when: root.sheetMode")), 2);

        // A sheet parents to the overlay, not to the control: the anchor is
        // the thing it is deliberately ignoring.
        QVERIFY(src.contains(QStringLiteral("parent: sheetMode ? overlayItem")));
    }

    void sheetsDropTheResizeGrip()
    {
        for (const QString &file : { QStringLiteral("EmojiPicker.qml"),
                                     QStringLiteral("GifPicker.qml") }) {
            const QString src = readQml(file);
            QVERIFY2(!src.isEmpty(), qPrintable(file));
            const int grip = src.indexOf(QStringLiteral("PopupResizeGrip {"));
            QVERIFY2(grip >= 0, qPrintable(file));
            // EmojiPicker routes it through gripShown, which also drops the
            // grab band the grip needs; GifPicker gates the grip directly.
            const bool gated = src.mid(grip, 320).contains(
                                   QStringLiteral("visible: picker.resizable"))
                || (src.mid(grip, 320).contains(
                        QStringLiteral("visible: picker.gripShown"))
                    && src.contains(QStringLiteral(
                        "readonly property bool gripShown: !compact && resizable")));
            QVERIFY2(gated,
                     qPrintable(QStringLiteral("%1 keeps a drag grip on a "
                                               "fixed-size sheet").arg(file)));
        }
    }

    void timelinePaneOffersBackOnlyWhenCompact()
    {
        const QString src = readQml(QStringLiteral("TimelinePane.qml"));
        QVERIFY(!src.isEmpty());
        QVERIFY(src.contains(QStringLiteral("signal backRequested()")));

        const int button = src.indexOf(QStringLiteral("compactBackButton"));
        QVERIFY2(button >= 0, "the room header needs a back affordance in "
                              "single-column mode");
        // The visibility gate must sit with the button, not somewhere hopeful
        // further down the file.
        const QString nearby = src.mid(button, 240);
        QVERIFY2(nearby.contains(QStringLiteral("FormFactor.compact")),
                 "the back button must be gated on the compact size class so "
                 "the desktop header is unchanged");
    }

    // Settings is a 260 px section nav beside a content pane. On a phone
    // that nav is most of the window and, before this gate, never went
    // away — the first FP4 run could open Settings and reach nothing in it.
    // Below the compact breakpoint the two columns must be two pages with a
    // back affordance, the same shape MainScreen.qml gives rooms/timeline.
    void settingsBecomesTwoPagesWhenCompact()
    {
        const QString src = readQml(QStringLiteral("SettingsScreen.qml"));
        QVERIFY(!src.isEmpty());
        QVERIFY(src.contains(QStringLiteral(
            "readonly property bool singleColumn: FormFactor.compact")));

        // Both columns gate on the page, and only when single-column.
        const int nav = src.indexOf(QStringLiteral("settingsNavColumn"));
        QVERIFY2(nav >= 0, "the nav column must be identifiable");
        QVERIFY(src.mid(nav, 160).contains(QStringLiteral(
            "visible: !root.singleColumn || root.compactPage === \"nav\"")));
        const int content = src.indexOf(QStringLiteral("settingsContentPane"));
        QVERIFY2(content >= 0, "the content pane must be identifiable");
        QVERIFY(src.mid(content, 160).contains(QStringLiteral(
            "visible: !root.singleColumn || root.compactPage === \"content\"")));

        // Forward navigation keys on the section, so search results and
        // deep links reach the content page too; a repeat tap on the
        // current section still navigates.
        // Anchored on the handler, not a fixed window after it.
        const int sectionHandler =
            src.indexOf(QStringLiteral("onSectionChanged: {"));
        QVERIFY(sectionHandler >= 0);
        const int sectionHandlerEnd =
            src.indexOf(QStringLiteral("\n    }"), sectionHandler);
        QVERIFY(src.mid(sectionHandler, sectionHandlerEnd - sectionHandler)
                    .contains(QStringLiteral("root.compactPage = \"content\"")));

        // And a way back, gated on the compact size class so the desktop
        // header is unchanged.
        const int button = src.indexOf(QStringLiteral("settingsCompactBackButton"));
        QVERIFY2(button >= 0, "the settings header needs a back affordance in "
                              "single-column mode");
        // Anchor on the expressions, not a fixed window after the name — a
        // comment inside the button is enough to push them past one.
        const int nextObject =
            src.indexOf(QStringLiteral("objectName:"), button + 1);
        const int gate = src.indexOf(QStringLiteral(
            "visible: root.singleColumn && root.compactPage === \"content\""),
            button);
        QVERIFY2(gate > button && gate < nextObject,
                 "the back button's own visibility must gate on single-column");
        const int back = src.indexOf(QStringLiteral(
            "onClicked: root.compactPage = \"nav\""), button);
        QVERIFY2(back > button && back < nextObject,
                 "the back button must return to the nav page");
    }
};

QTEST_MAIN(FormFactorQmlTest)
#include "FormFactorQmlTest.moc"
