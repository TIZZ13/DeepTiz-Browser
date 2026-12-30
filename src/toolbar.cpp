#include "toolbar.h"
#include "folderreordermenu.h"
#include <QPointer>
#include "downloadmanager.h"
#include "filescanner.h"
#include "icons.h"
#include "theme.h"
#include "util.h"
#include "widgets.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QDrag>
#include <QMimeData>
#include <QEvent>
#include <QFileInfo>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLayout>
#include <QMenu>
#include <QPainter>
#include <QStringListModel>
#include <QProgressBar>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>
#include "i18n.h"

namespace {

QColor mixColor(const QColor& a, const QColor& b, qreal t)
{
    t = qBound(0.0, t, 1.0);
    return QColor::fromRgbF(a.redF() * (1 - t) + b.redF() * t,
                            a.greenF() * (1 - t) + b.greenF() * t,
                            a.blueF() * (1 - t) + b.blueF() * t,
                            a.alphaF() * (1 - t) + b.alphaF() * t);
}

QString hexColor(const QColor& c)
{
    return c.name(QColor::HexRgb);
}

} // namespace

/* -------------------------------- AddressBar ------------------------------- */

AddressBar::AddressBar(Theme* theme, QWidget* parent)
    : QWidget(parent), m_theme(theme)
{
    setAttribute(Qt::WA_TranslucentBackground, true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFixedHeight(36);

    m_site = new IconButton(QStringLiteral("shield"), QColor("#8C9CB5"), QColor("#E8EEF8"),
                            I18n::t(QStringLiteral("Защита и разрешения для сайта")), 16, this);
    m_site->setButtonSize(28, 28);

    m_edit = new TypingLineEdit(this);
    m_edit->setFrame(false);
    m_edit->setAttribute(Qt::WA_MacShowFocusRect, false);
    m_edit->setPlaceholderText(I18n::t(QStringLiteral("Введите адрес или поисковый запрос")));
    m_edit->setClearButtonEnabled(false);
    m_edit->installEventFilter(this);
    m_edit->setMinimumWidth(60);
    m_completer = new QCompleter(this);
    m_completer->setCaseSensitivity(Qt::CaseInsensitive);
    m_completer->setFilterMode(Qt::MatchContains);
    m_completer->setCompletionMode(QCompleter::PopupCompletion);
    m_completer->setMaxVisibleItems(10);
    m_completer->setModelSorting(QCompleter::UnsortedModel);
    m_edit->setCompleter(m_completer);

    m_star = new IconButton(QStringLiteral("star"), QColor("#8C9CB5"), QColor("#4C6FA8"),
                            I18n::t(QStringLiteral("Добавить в закладки (Ctrl+D)")), 15, this);
    m_star->setButtonSize(28, 28);
    m_star->setCheckable(true);

    auto* lay = new QHBoxLayout(this);
    lay->setContentsMargins(4, 0, 4, 0);
    lay->setSpacing(2);
    lay->addWidget(m_site);
    lay->addWidget(m_edit, 1);
    lay->addWidget(m_star);

    connect(m_edit, &QLineEdit::returnPressed, this, [this]() {
        const QString t = m_edit->text().trimmed();
        emit navigateRequested(t);
        m_edit->clearFocus();
    });
    connect(m_site, &QAbstractButton::clicked, this, &AddressBar::siteClicked);
    connect(m_star, &QAbstractButton::clicked, this, &AddressBar::bookmarkClicked);

    m_focusAnim = new QVariantAnimation(this);
    m_focusAnim->setDuration(140);
    m_focusAnim->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_focusAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        m_borderT = v.toReal();
        update();
    });

    refreshTheme();
}

void AddressBar::animateFocus(qreal target)
{
    m_focusAnim->stop();
    if (!m_theme || !m_theme->animations()) {
        m_borderT = target;
        update();
        return;
    }
    m_focusAnim->setStartValue(m_borderT);
    m_focusAnim->setEndValue(target);
    m_focusAnim->start();
}

void AddressBar::setUrl(const QUrl& url)
{
    m_url = url;
    updateSiteButton();
    applyTextForState();
    update();
}

void AddressBar::applyTextForState()
{
    if (!m_edit) return;
    if (m_hasFocus) return;
    const QString pretty = dt::prettyUrl(m_url, m_showFull);
    if (m_edit->text() != pretty) m_edit->setText(pretty);
    m_edit->setCursorPosition(0);
}

bool AddressBar::hasNavigationDraft() const
{
    return m_hasFocus && m_edit && !m_edit->text().trimmed().isEmpty()
        && m_edit->text()!=dt::prettyUrl(m_url,m_showFull) && m_edit->text()!=m_url.toString();
}

void AddressBar::setBookmarked(bool bookmarked)
{
    m_bookmarked = bookmarked;
    m_star->setChecked(bookmarked);
    m_star->setIconName(bookmarked ? QStringLiteral("star-filled") : QStringLiteral("star"));
    m_star->setToolTip(bookmarked ? I18n::t(QStringLiteral("Убрать из закладок (Ctrl+D)"))
                                 : I18n::t(QStringLiteral("Добавить в закладки (Ctrl+D)")));
    update();
}

void AddressBar::setShowFull(bool showFull)
{
    m_showFull = showFull;
    applyTextForState();
}

void AddressBar::setCompact(bool compact)
{
    if (m_compact == compact) return;
    m_compact = compact;
    setFixedHeight(compact ? 32 : 36);
    m_site->setButtonSize(compact ? 26 : 28, compact ? 26 : 28);
    m_star->setButtonSize(compact ? 26 : 28, compact ? 26 : 28);
    if (auto* lay = layout()) {
        lay->setContentsMargins(compact ? 3 : 4, 0, compact ? 3 : 4, 0);
    }
    updateEditStyle();
    updateGeometry();
}

void AddressBar::updateEditStyle()
{
    if (!m_theme || !m_edit) return;
    const ThemeColors& c = m_theme->colors();
    QPalette pal = m_edit->palette();
    pal.setColor(QPalette::Text, c.text);
    pal.setColor(QPalette::PlaceholderText, c.faint);
    pal.setColor(QPalette::Highlight, c.accent);
    pal.setColor(QPalette::HighlightedText, Qt::white);
    m_edit->setPalette(pal);
    if (m_edit) {
        m_edit->setTypingAnimationEnabled(m_theme->typingAnimation() && m_theme->colors().animations);
        m_edit->setTypingStyle(m_theme->typingStyle());
    }
    const int px = m_compact ? 12 : 13;
    m_edit->setStyleSheet(QStringLiteral(
        "QLineEdit { background: transparent; border: none; font-size: %1px; padding: 0px; }").arg(px));
}

void AddressBar::updateSiteButton()
{
    if (!m_theme || !m_site) return;
    const ThemeColors& c = m_theme->colors();
    const QString scheme = m_url.scheme().toLower();
    if (scheme == QLatin1String("https")) {
        m_site->setIconName(QStringLiteral("shield-check"));
        m_site->setColors(c.accent, c.accentHover);
        m_site->setToolTip(I18n::t(QStringLiteral("Защищённое соединение (HTTPS). Защита и разрешения для сайта")));
    } else if (scheme == QLatin1String("deeptiz")) {
        m_site->setIconName(QStringLiteral("shield-check"));
        m_site->setColors(c.accent, c.accentHover);
        m_site->setToolTip(I18n::t(QStringLiteral("Внутренняя страница DeepTiz. Защита и разрешения")));
    } else if (scheme == QLatin1String("http")) {
        m_site->setIconName(QStringLiteral("shield"));
        m_site->setColors(c.muted, c.text);
        m_site->setToolTip(I18n::t(QStringLiteral("Незащищённое соединение (HTTP). Защита и разрешения для сайта")));
    } else {
        m_site->setIconName(QStringLiteral("globe"));
        m_site->setColors(c.muted, c.text);
        m_site->setToolTip(I18n::t(QStringLiteral("Защита и разрешения")));
    }
}

void AddressBar::refreshTheme()
{
    if (!m_theme) return;
    const ThemeColors& c = m_theme->colors();
    m_star->setColors(c.muted, c.accent);
    m_star->setToolTip(m_bookmarked ? I18n::t(QStringLiteral("Убрать из закладок (Ctrl+D)"))
                                    : I18n::t(QStringLiteral("Добавить в закладки (Ctrl+D)")));
    updateSiteButton();
    updateEditStyle();
    update();
}

void AddressBar::setSuggestions(const QStringList& items)
{
    if (!m_completer) return;
    if (auto* model=qobject_cast<QStringListModel*>(m_completer->model())) {
        if (model->stringList()!=items) model->setStringList(items);
        return;
    }
    m_completer->setModel(new QStringListModel(items,m_completer));
}

void AddressBar::focusAddress()
{
    m_edit->setFocus(Qt::ShortcutFocusReason);
    m_edit->selectAll();
}

void AddressBar::clearAddressFocus()
{
    m_edit->clearFocus();
}

void AddressBar::onFocusIn()
{
    m_hasFocus = true;
    animateFocus(1.0);
    if (m_url.isValid() && !m_url.isEmpty()) m_edit->setText(m_url.toString());
    else m_edit->selectAll();
    m_edit->setFocus(Qt::OtherFocusReason);
    m_edit->selectAll();
}

void AddressBar::onFocusOut()
{
    m_hasFocus = false;
    animateFocus(0.0);
    applyTextForState();
}

bool AddressBar::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_edit) {
        if (event->type() == QEvent::FocusIn) {
            onFocusIn();
        } else if (event->type() == QEvent::FocusOut) {
            onFocusOut();
        } else if (event->type() == QEvent::KeyPress) {
            auto* ke = static_cast<QKeyEvent*>(event);
            if (ke->key() == Qt::Key_Escape) {
                m_edit->clearFocus();
                return true;
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void AddressBar::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    if (!m_theme) return;
    const ThemeColors& c = m_theme->colors();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const QPainterPath path = roundedPath(r, 10.0, 10.0, 10.0, 10.0);

    QColor fill = c.surfaceAlt;
    fill.setAlpha(238);
    p.fillPath(path, fill);

    QColor border = c.border;
    if (m_borderT > 0.001) {
        QColor focus = QColor(235, 235, 240, 58);
        border = mixColor(c.border, focus, m_borderT);
    }
    p.setPen(QPen(border, 1.0));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
}

/* --------------------------------- Toolbar --------------------------------- */

Toolbar::Toolbar(Theme* theme, QWidget* parent)
    : PanelWidget(theme, parent)
{
    setUseSurfaceAlt(false);
    setCorners(0, 0, 0, 0);
    setBorderEdges(false, true, false, false);
    setFixedHeight(48);

    const ThemeColors& c = theme->colors();
    m_back = new IconButton(QStringLiteral("arrow-left"), c.muted, c.text,
                            I18n::t(QStringLiteral("Назад (Alt+←)")), 18, this);
    m_forward = new IconButton(QStringLiteral("arrow-right"), c.muted, c.text,
                               I18n::t(QStringLiteral("Вперёд (Alt+→)")), 18, this);
    m_reload = new IconButton(QStringLiteral("rotate-cw"), c.muted, c.text,
                              I18n::t(QStringLiteral("Обновить (F5)")), 18, this);
    m_home = new IconButton(QStringLiteral("home"), c.muted, c.text,
                            I18n::t(QStringLiteral("Домашняя страница")), 18, this);
    m_pinnedBox = new QWidget(this);
    m_pinnedLayout = new QHBoxLayout(m_pinnedBox);
    m_pinnedLayout->setContentsMargins(0, 0, 0, 0);
    m_pinnedLayout->setSpacing(2);
    m_pinnedBox->hide();
    m_extensions = new IconButton(QStringLiteral("puzzle"), c.muted, c.text, I18n::t(QStringLiteral("Расширения")), 18, this);
    m_downloads = new IconButton(QStringLiteral("download"), c.muted, c.text,
                                 I18n::t(QStringLiteral("Загрузки (Ctrl+J)")), 18, this);
    m_address = new AddressBar(theme, this);

    auto* lay = new QHBoxLayout(this);
    lay->setContentsMargins(8, 0, 8, 0);
    lay->setSpacing(2);
    lay->addWidget(m_back);
    lay->addWidget(m_forward);
    lay->addWidget(m_reload);
    lay->addWidget(m_home);
    lay->addWidget(m_address, 1);
    lay->addWidget(m_pinnedBox);
    lay->addWidget(m_extensions);
    lay->addWidget(m_downloads);

    connect(m_back, &QAbstractButton::clicked, this, &Toolbar::backRequested);
    connect(m_forward, &QAbstractButton::clicked, this, &Toolbar::forwardRequested);
    connect(m_reload, &QAbstractButton::clicked, this, [this]() {
        if (m_loading) emit stopRequested();
        else emit reloadRequested();
    });
    connect(m_home, &QAbstractButton::clicked, this, &Toolbar::homeRequested);
    connect(m_downloads, &QAbstractButton::clicked, this, &Toolbar::downloadsRequested);
    connect(m_extensions, &QAbstractButton::clicked, this, &Toolbar::extensionsRequested);
    connect(m_address, &AddressBar::navigateRequested, this, &Toolbar::navigateRequested);
    connect(m_address, &AddressBar::bookmarkClicked, this, &Toolbar::bookmarkClicked);
    connect(m_address, &AddressBar::siteClicked, this, &Toolbar::siteClicked);

    setLoading(false);
    setCanGoBack(false);
    setCanGoForward(false);
    applySizes();
}

void Toolbar::applySizes()
{
    setFixedHeight(m_compact ? 42 : 48);
    const int btn = m_compact ? 30 : 32;
    for (IconButton* b : { m_back, m_forward, m_reload, m_home, m_extensions, m_downloads }) {
        b->setButtonSize(btn, btn);
        b->setIconSize(m_compact ? 17 : 18);
    }
    for (IconButton* b : m_pinnedButtons) {
        b->setButtonSize(btn, btn);
        b->setIconSize(m_compact ? 17 : 18);
    }
    if (auto* lay = layout()) lay->setContentsMargins(m_compact ? 6 : 8, 0, m_compact ? 6 : 8, 0);
    m_address->setCompact(m_compact);
}

void Toolbar::setCompact(bool compact)
{
    if (m_compact == compact) return;
    m_compact = compact;
    applySizes();
}

void Toolbar::updateReloadButton()
{
    if (!m_reload) return;
    if (m_loading) {
        m_reload->setIconName(QStringLiteral("x"));
        m_reload->setToolTip(I18n::t(QStringLiteral("Остановить загрузку (Esc)")));
    } else {
        m_reload->setIconName(QStringLiteral("rotate-cw"));
        m_reload->setToolTip(I18n::t(QStringLiteral("Обновить (F5)")));
    }
    m_reload->update();
}

void Toolbar::setLoading(bool loading)
{
    if (m_loading == loading) {
        updateReloadButton();
        return;
    }
    m_loading = loading;
    if (!loading) m_progress = 0;
    updateReloadButton();
    update();
}

void Toolbar::setProgress(int progress)
{
    const int p = qBound(0, progress, 100);
    if (m_progress == p) return;
    m_progress = p;
    update();
}

void Toolbar::paintEvent(QPaintEvent* event)
{
    PanelWidget::paintEvent(event);
    if (!m_loading || !theme()) return;
    const ThemeColors& c = theme()->colors();
    const qreal w = width();
    const qreal y = height() - 2.0;
    const qreal filled = w * qBound(0, m_progress, 100) / 100.0;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(QRectF(0, y, w, 2.0), QColor(255, 255, 255, 10));
    if (filled > 0.5) {
        QColor bar = c.accent;
        bar.setAlpha(165);
        p.fillRect(QRectF(0, y, filled, 2.0), bar);
    }
}

void Toolbar::setCanGoBack(bool can)
{
    m_back->setEnabled(can);
}

void Toolbar::setCanGoForward(bool can)
{
    m_forward->setEnabled(can);
}

void Toolbar::setHomeVisible(bool visible)
{
    m_home->setVisible(visible);
}

void Toolbar::setAddress(const QUrl& url, bool bookmarked)
{
    m_address->setUrl(url);
    m_address->setBookmarked(bookmarked);
}

void Toolbar::setShowFullUrl(bool showFull)
{
    m_address->setShowFull(showFull);
}

void Toolbar::setDownloadsProgress(int activeCount, qreal progress)
{
    if (!m_downloads) return;
    if (activeCount > 0) {
        const QColor accent = theme() ? theme()->colors().accent : QColor();
        m_downloads->setProgress(qBound(0.0, progress, 1.0), accent);
        m_downloads->setToolTip(I18n::t(QStringLiteral("Загрузки — активно: %1")).arg(activeCount));
    } else {
        m_downloads->setProgress(-1.0);
        m_downloads->setToolTip(I18n::t(QStringLiteral("Загрузки")));
        if (m_extensions) m_extensions->setToolTip(I18n::t(QStringLiteral("Расширения")));
    }
}

void Toolbar::focusAddress()
{
    m_address->focusAddress();
}

void Toolbar::clearAddressFocus()
{
    m_address->clearAddressFocus();
}

void Toolbar::retranslate()
{
    if (m_back) m_back->setToolTip(I18n::t(QStringLiteral("Назад (Alt+←)")));
    if (m_forward) m_forward->setToolTip(I18n::t(QStringLiteral("Вперёд (Alt+→)")));
    if (m_home) m_home->setToolTip(I18n::t(QStringLiteral("Домашняя страница")));
    if (m_downloads) m_downloads->setToolTip(I18n::t(QStringLiteral("Загрузки")));
    updateReloadButton();
    if (m_address) m_address->refreshTheme();
}

void Toolbar::refreshTheme()
{
    if (!theme()) return;
    const ThemeColors& c = theme()->colors();
    for (IconButton* b : { m_back, m_forward, m_reload, m_home, m_extensions, m_downloads }) {
        b->setColors(c.muted, c.text);
    }
    m_address->refreshTheme();
    update();
}

/* ------------------------------- BookmarksBar ------------------------------ */

BookmarksBar::BookmarksBar(Theme* theme, QWidget* parent)
    : PanelWidget(theme, parent), m_theme(theme)
{
    setUseSurfaceAlt(false);
    setCorners(0, 0, 0, 0);
    setBorderEdges(false, true, false, false);
    setFixedHeight(34);

    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);

    m_scroll = new QScrollArea(this);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setWidgetResizable(true);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setFocusPolicy(Qt::NoFocus);
    m_scroll->setStyleSheet(QStringLiteral(
        "QScrollArea { background: transparent; border: none; }"
        "QScrollArea > QWidget > QWidget { background: transparent; }"));
    m_scroll->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    m_scroll->viewport()->installEventFilter(this);
    m_scroll->viewport()->setAcceptDrops(true);

    m_inner = new QWidget(m_scroll);
    m_inner->setAttribute(Qt::WA_TranslucentBackground, true);
    m_inner->setStyleSheet(QStringLiteral("background: transparent;"));
    m_inner->installEventFilter(this);
    m_inner->setAcceptDrops(true);
    m_innerLayout = new QHBoxLayout(m_inner);
    m_innerLayout->setContentsMargins(10, 0, 10, 0);
    m_innerLayout->setSpacing(2);
    m_scroll->setWidget(m_inner);
    lay->addWidget(m_scroll);
}

void BookmarksBar::setBookmarks(const QList<Bookmark>& items)
{
    m_bookmarks = items;
    rebuild();
}

void BookmarksBar::setCompact(bool compact)
{
    if (m_compact == compact) return;
    m_compact = compact;
    setFixedHeight(compact ? 30 : 34);
    rebuild();
}

void BookmarksBar::refreshTheme()
{
    rebuild();
    update();
}

void BookmarksBar::refreshFavicon(const QString& host)
{
    if (!m_theme || !m_innerLayout || host.isEmpty()) return;
    const auto& c=m_theme->colors();
    // A changed site icon does not affect the bookmark hierarchy or any
    // other buttons. Keep existing widgets, menus, focus and drag state.
    for (int i=0;i<m_innerLayout->count();++i) {
        auto* button=qobject_cast<QToolButton*>(m_innerLayout->itemAt(i)->widget());
        if (!button || button->property("bmType").toInt()!=BookmarkStore::TypeBookmark) continue;
        const QString url=button->property("bmUrl").toString();
        if (QUrl(url).host().toLower()!=host) continue;
        QIcon fav=m_faviconProvider?m_faviconProvider(url):QIcon();
        if (fav.isNull()||fav.availableSizes().isEmpty())
            fav=QIcon(Icons::pixmap(QStringLiteral("globe"),14,c.muted));
        button->setIcon(fav);
    }
}

void BookmarksBar::rebuild()
{
    if (!m_innerLayout || !m_theme) return;
    while (QLayoutItem* item = m_innerLayout->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->removeEventFilter(this);
            w->hide();
            w->deleteLater();
        }
        delete item;
    }
    m_inner->setMinimumWidth(0);

    const ThemeColors& c = m_theme->colors();
    QList<Bookmark> roots;
    for (const Bookmark& b : std::as_const(m_bookmarks)) {
        if (b.parentId.isEmpty()) roots.append(b);
    }
    if (roots.isEmpty()) {
        auto* empty = new QLabel(I18n::t(QStringLiteral("Закладки не добавлены · ПКМ — добавить папку")), m_inner);
        QFont f = empty->font();
        f.setPixelSize(12);
        empty->setFont(f);
        empty->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(hexColor(c.muted)));
        m_innerLayout->addWidget(empty);
        m_innerLayout->addStretch(1);
        m_innerLayout->activate();
        return;
    }

    const int btnH = m_compact ? 24 : 28;
    QFont bf = font();
    bf.setPixelSize(12);
    bf.setWeight(QFont::Normal);
    const QFontMetrics fm(bf);

    for (const Bookmark& b : roots) {
        if (b.type == BookmarkStore::TypeSeparator) {
            auto* sep = new QLabel(QStringLiteral("|"), m_inner);
            sep->setAlignment(Qt::AlignCenter);
            sep->setFixedWidth(10);
            sep->setFixedHeight(btnH);
            QFont sf = sep->font();
            sf.setPixelSize(15);
            sep->setFont(sf);
            sep->setStyleSheet(QStringLiteral("color: %1; background: transparent; padding-bottom: 1px;").arg(hexColor(c.faint)));
            sep->setProperty("bmId", b.id);
            sep->setProperty("bmType", 2);
            sep->setProperty("bmParent", b.parentId);
            sep->setAcceptDrops(true);
            sep->setToolTip(I18n::t(QStringLiteral("Разделитель")));
            sep->installEventFilter(this);
            m_innerLayout->addWidget(sep);
            continue;
        }
        auto* btn = new QToolButton(m_inner);
        btn->setObjectName(QStringLiteral("bookmarkButton"));
        btn->setFont(bf);
        btn->setAutoRaise(true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFocusPolicy(Qt::NoFocus);
        btn->setFixedHeight(btnH);
        btn->setIconSize(QSize(15, 15));
        btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        btn->setProperty("bmId", b.id);
        btn->setProperty("bmType", b.type);
        btn->setProperty("bmTitle", b.title);
        btn->setProperty("bmParent", b.parentId);
        btn->installEventFilter(this);
        btn->setAcceptDrops(true);
        btn->setMouseTracking(true);
        if (b.type == BookmarkStore::TypeFolder) {
            btn->setProperty("bmUrl", QString());
            btn->setText(fm.elidedText(b.title.trimmed().isEmpty() ? I18n::t(QStringLiteral("Папка")) : b.title.trimmed(), Qt::ElideRight, 170));
            btn->setIcon(QIcon(Icons::pixmap(QStringLiteral("folder"), 14, c.muted)));
            int n = 0;
            for (const Bookmark& ch : std::as_const(m_bookmarks)) {
                if (ch.parentId == b.id && ch.type == BookmarkStore::TypeBookmark) ++n;
            }
            btn->setToolTip(I18n::t(QStringLiteral("%1 — папка закладок (%2)\nЛКМ — открыть, ПКМ — переименовать/удалить")).arg(b.title).arg(n));
            const QString folderId = b.id;
            connect(btn, &QToolButton::clicked, this, [this, folderId, btn]() {
                showFolderMenu(folderId, btn->mapToGlobal(QPoint(0, btn->height())));
            });
        } else {
            const QString title = b.title.trimmed().isEmpty() ? b.url : b.title.trimmed();
            btn->setProperty("bmUrl", b.url);
            btn->setText(fm.elidedText(title, Qt::ElideRight, 150));
            QIcon fav = m_faviconProvider ? m_faviconProvider(b.url) : QIcon();
            if (fav.isNull() || fav.availableSizes().isEmpty()) {
                fav = QIcon(Icons::pixmap(QStringLiteral("globe"), 14, c.muted));
            }
            btn->setIcon(fav);
            btn->setToolTip(b.url + I18n::t(QStringLiteral("\nЛКМ — открыть в новой вкладке\nПКМ — переименовать/удалить")));
            const QString url = b.url;
            connect(btn, &QToolButton::clicked, this, [this, url]() {
                emit openRequested(url, true);
            });
        }
        m_innerLayout->addWidget(btn);
    }
    m_innerLayout->addStretch(1);
    m_innerLayout->activate();
    m_inner->setMinimumWidth(m_innerLayout->sizeHint().width());
    QTimer::singleShot(0, this, [this]() {
        if (!m_innerLayout || !m_inner) return;
        m_innerLayout->invalidate();
        m_inner->setMinimumWidth(m_innerLayout->sizeHint().width());
    });
}

QMenu* BookmarksBar::makeFolderMenu(QWidget* parent, const QString& folderId)
{
    return new FolderReorderMenu(parent, m_theme->animations(),
        [this, folderId](const QString& id, const QString& before) {
            // A second browser window may have changed the open menu's model.
            bool itemHere = false, anchorHere = before.isEmpty();
            for (const Bookmark& b : std::as_const(m_bookmarks)) {
                if (b.parentId != folderId) continue;
                if (b.id == id) itemHere = true;
                if (b.id == before) anchorHere = true;
            }
            if (!itemHere || !anchorHere || id == before) return false;
            emit reorderRequested(id, folderId, before);
            return true;
        });
}

void BookmarksBar::buildFolderMenu(QMenu* menu, const QString& folderId, const ThemeColors& c)
{
    menu->setProperty("dtBmMenu", true);
    menu->installEventFilter(this);
    bool any = false;
    for (const Bookmark& b : std::as_const(m_bookmarks)) {
        if (b.parentId != folderId) continue;
        any = true;
        if (b.type == BookmarkStore::TypeSeparator) {
            menu->addSeparator()->setData(b.id);
            continue;
        }
        if (b.type == BookmarkStore::TypeFolder) {
            QMenu* sub = makeFolderMenu(menu, b.id);
            sub->setTitle(b.title.trimmed().isEmpty() ? I18n::t(QStringLiteral("Папка")) : b.title);
            sub->setIcon(Icons::icon(QStringLiteral("folder"), c.muted, c.text));
            menu->addMenu(sub);
            sub->menuAction()->setData(b.id);
            buildFolderMenu(sub, b.id, c);
            continue;
        }
        QIcon fav = m_faviconProvider ? m_faviconProvider(b.url) : QIcon();
        if (fav.isNull() || fav.availableSizes().isEmpty()) fav = Icons::icon(QStringLiteral("globe"), c.muted, c.text);
        QAction* a = menu->addAction(fav, b.title.trimmed().isEmpty() ? b.url : b.title);
        a->setData(b.id);
        const QString url = b.url;
        connect(a, &QAction::triggered, this, [this, url]() { emit openRequested(url, true); });
    }
    if (!any) {
        QAction* empty = menu->addAction(I18n::t(QStringLiteral("Папка пуста")));
        empty->setEnabled(false);
    }
    menu->addSeparator();
    QAction* addCur = menu->addAction(Icons::icon(QStringLiteral("plus"), c.muted, c.text),
                                      I18n::t(QStringLiteral("Добавить текущую страницу")));
    connect(addCur, &QAction::triggered, this, [this, folderId]() { emit addCurrentRequested(folderId); });
    QAction* addFolder = menu->addAction(Icons::icon(QStringLiteral("folder"), c.muted, c.text),
                                         I18n::t(QStringLiteral("Создать папку внутри")));
    connect(addFolder, &QAction::triggered, this, [this, folderId]() { emit createFolderRequested(folderId); });
    QAction* ren = menu->addAction(Icons::icon(QStringLiteral("folder"), c.muted, c.text),
                                   I18n::t(QStringLiteral("Переименовать папку…")));
    connect(ren, &QAction::triggered, this, [this, folderId]() { emit renameRequested(folderId); });
    QAction* del = menu->addAction(Icons::icon(QStringLiteral("trash"), c.muted, c.danger),
                                   I18n::t(QStringLiteral("Удалить папку")));
    connect(del, &QAction::triggered, this, [this, folderId]() { emit removeItemRequested(folderId); });
}

void BookmarksBar::showItemContextMenu(const QPoint& globalPos, const QString& id)
{
    const Bookmark item = [&]() {
        for (const Bookmark& b : std::as_const(m_bookmarks)) if (b.id == id) return b;
        return Bookmark{};
    }();
    if (item.id.isEmpty() || !m_theme) return;
    const QPoint pos = globalPos;
    const Bookmark cur = item;
    const ThemeColors tc = m_theme->colors();
    const int type = cur.type;
    const QString url = cur.url;
    QMenu menu(this);
    menu.setAttribute(Qt::WA_TranslucentBackground, true);
        if (type == 0 && !url.isEmpty()) {
            menu.addAction(Icons::icon(QStringLiteral("external"), tc.muted, tc.text),
                           I18n::t(QStringLiteral("Открыть в новой вкладке")), this, [this, url]() { emit openRequested(url, true); });
            menu.addAction(Icons::icon(QStringLiteral("globe"), tc.muted, tc.text),
                           I18n::t(QStringLiteral("Открыть в текущей вкладке")), this, [this, url]() { emit openRequested(url, false); });
            QMenu* move = menu.addMenu(Icons::icon(QStringLiteral("folder"), tc.muted, tc.text), I18n::t(QStringLiteral("Переместить в папку")));
            move->setAttribute(Qt::WA_TranslucentBackground, true);
            if (!cur.parentId.isEmpty()) {
                QAction* root = move->addAction(I18n::t(QStringLiteral("Без папки (на панель)")));
                connect(root, &QAction::triggered, this, [this, id]() { emit moveRequested(id, QString()); });
            }
            QList<QPair<QString, QString>> targets;
            collectFolderTargets(QString(), QString(), targets);
            for (const auto& pr : targets) {
                if (cur.type == BookmarkStore::TypeFolder && (pr.first == id)) continue;
                QAction* a = move->addAction(Icons::icon(QStringLiteral("folder"), tc.muted, tc.text), pr.second);
                a->setCheckable(true);
                a->setChecked(pr.first == cur.parentId);
                const QString fid = pr.first;
                connect(a, &QAction::triggered, this, [this, id, fid]() { emit moveRequested(id, fid); });
            }
            if (targets.isEmpty()) {
                QAction* none = move->addAction(I18n::t(QStringLiteral("Папок пока нет — создайте папку в пустом месте панели")));
                none->setEnabled(false);
            }
            menu.addSeparator();
            menu.addAction(Icons::icon(QStringLiteral("folder"), tc.muted, tc.text),
                           I18n::t(QStringLiteral("Переименовать закладку…")), this, [this, id]() { emit renameRequested(id); });
            menu.addSeparator();
            menu.addAction(Icons::icon(QStringLiteral("plus"), tc.muted, tc.text),
                           I18n::t(QStringLiteral("Вставить разделитель перед")), this, [this, id]() { emit separatorNearRequested(id, false); });
            menu.addAction(Icons::icon(QStringLiteral("plus"), tc.muted, tc.text),
                           I18n::t(QStringLiteral("Вставить разделитель после")), this, [this, id]() { emit separatorNearRequested(id, true); });
            menu.addSeparator();
            menu.addAction(Icons::icon(QStringLiteral("trash"), tc.muted, tc.danger),
                           I18n::t(QStringLiteral("Удалить закладку")), this, [this, id]() { emit removeItemRequested(id); });
        } else if (type == 1) {
            menu.addAction(Icons::icon(QStringLiteral("folder"), tc.muted, tc.text),
                           I18n::t(QStringLiteral("Переименовать папку…")), this, [this, id]() { emit renameRequested(id); });
            menu.addAction(Icons::icon(QStringLiteral("folder"), tc.muted, tc.text),
                           I18n::t(QStringLiteral("Создать папку внутри")), this, [this, id]() { emit createFolderRequested(id); });
            QMenu* mv = menu.addMenu(Icons::icon(QStringLiteral("folder"), tc.muted, tc.text), I18n::t(QStringLiteral("Переместить в папку")));
            mv->setAttribute(Qt::WA_TranslucentBackground, true);
            if (!cur.parentId.isEmpty()) {
                QAction* root = mv->addAction(I18n::t(QStringLiteral("Без папки (на панель)")));
                connect(root, &QAction::triggered, this, [this, id]() { emit moveRequested(id, QString()); });
            }
            QList<QPair<QString, QString>> targets;
            collectFolderTargets(QString(), QString(), targets);
            for (const auto& pr : targets) {
                if (pr.first == id) continue;
                QAction* a = mv->addAction(Icons::icon(QStringLiteral("folder"), tc.muted, tc.text), pr.second);
                const QString fid = pr.first;
                connect(a, &QAction::triggered, this, [this, id, fid]() { emit moveRequested(id, fid); });
            }
            menu.addAction(Icons::icon(QStringLiteral("external"), tc.muted, tc.text),
                           I18n::t(QStringLiteral("Открыть все вкладки папки")), this, [this, id]() {
                for (const Bookmark& b : std::as_const(m_bookmarks)) {
                    if (b.parentId == id && b.type == BookmarkStore::TypeBookmark) emit openRequested(b.url, true);
                }
            });
            menu.addSeparator();
            menu.addAction(Icons::icon(QStringLiteral("plus"), tc.muted, tc.text),
                           I18n::t(QStringLiteral("Вставить разделитель перед")), this, [this, id]() { emit separatorNearRequested(id, false); });
            menu.addAction(Icons::icon(QStringLiteral("plus"), tc.muted, tc.text),
                           I18n::t(QStringLiteral("Вставить разделитель после")), this, [this, id]() { emit separatorNearRequested(id, true); });
            menu.addSeparator();
            menu.addAction(Icons::icon(QStringLiteral("trash"), tc.muted, tc.danger),
                           I18n::t(QStringLiteral("Удалить папку")), this, [this, id]() { emit removeItemRequested(id); });
        } else if (type == 2) {
            menu.addAction(Icons::icon(QStringLiteral("plus"), tc.muted, tc.text),
                           I18n::t(QStringLiteral("Вставить разделитель перед")), this, [this, id]() { emit separatorNearRequested(id, false); });
            menu.addAction(Icons::icon(QStringLiteral("plus"), tc.muted, tc.text),
                           I18n::t(QStringLiteral("Вставить разделитель после")), this, [this, id]() { emit separatorNearRequested(id, true); });
            menu.addSeparator();
            menu.addAction(Icons::icon(QStringLiteral("trash"), tc.muted, tc.danger),
                           I18n::t(QStringLiteral("Удалить разделитель")), this, [this, id]() { emit removeItemRequested(id); });
        }
    if (!menu.isEmpty()) menu.exec(pos);
}

void BookmarksBar::showFolderMenu(const QString& folderId, const QPoint& globalPos)
{
    if (!m_theme) return;
    QPointer<QMenu> menu(makeFolderMenu(this, folderId));
    buildFolderMenu(menu, folderId, m_theme->colors());
    menu->exec(globalPos);
    if (menu) menu->deleteLater();
}

void BookmarksBar::collectFolderTargets(const QString& parentId, const QString& prefix, QList<QPair<QString, QString>>& out) const
{
    for (const Bookmark& b : std::as_const(m_bookmarks)) {
        if (b.type != BookmarkStore::TypeFolder || b.parentId != parentId) continue;
        const QString label = prefix.isEmpty() ? b.title : (prefix + QStringLiteral(" / ") + b.title);
        out.append({ b.id, label });
        collectFolderTargets(b.id, label, out);
    }
}

void BookmarksBar::showEmptyMenu(const QPoint& globalPos)
{
    if (!m_theme) return;
    const ThemeColors c = m_theme->colors();
    QMenu menu(this);
    menu.setAttribute(Qt::WA_TranslucentBackground, true);
    QAction* addFolder = menu.addAction(Icons::icon(QStringLiteral("folder"), c.muted, c.text),
                                        I18n::t(QStringLiteral("Создать папку…")));
    connect(addFolder, &QAction::triggered, this, [this]() { emit createFolderRequested(QString()); });
    QAction* addSep = menu.addAction(Icons::icon(QStringLiteral("plus"), c.muted, c.text),
                                     I18n::t(QStringLiteral("Добавить разделитель  |")));
    connect(addSep, &QAction::triggered, this, &BookmarksBar::createSeparatorRequested);
    QAction* addCur = menu.addAction(Icons::icon(QStringLiteral("star"), c.muted, c.text),
                                     I18n::t(QStringLiteral("Добавить текущую страницу")));
    connect(addCur, &QAction::triggered, this, [this]() { emit addCurrentRequested(QString()); });
    menu.exec(globalPos);
}

void BookmarksBar::contextMenuEvent(QContextMenuEvent* event)
{
    showEmptyMenu(event->globalPos());
    event->accept();
}

bool BookmarksBar::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_scroll->viewport() && event->type() == QEvent::Wheel) {
        auto* we = static_cast<QWheelEvent*>(event);
        QScrollBar* sb = m_scroll->horizontalScrollBar();
        if (sb && sb->maximum() > sb->minimum()) {
            int delta = we->angleDelta().y();
            if (delta == 0) delta = we->angleDelta().x();
            sb->setValue(sb->value() - delta);
            we->accept();
            return true;
        }
        return false;
    }
    if ((watched == m_scroll->viewport() || watched == m_inner) && event->type() == QEvent::ContextMenu) {
        auto* ce = static_cast<QContextMenuEvent*>(event);
        showEmptyMenu(ce->globalPos());
        return true;
    }
    QWidget* w = qobject_cast<QWidget*>(watched);
    const QString dragMime = QStringLiteral("application/x-deeptiz-bookmark");
    if (w && w->property("bmType").isValid()) {
        const QEvent::Type et = event->type();
        if (et == QEvent::MouseButtonPress) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton && w->property("bmType").toInt() != 2) {
                m_dragCandidate = true;
                m_dragStart = me->globalPosition().toPoint();
                m_dragId = w->property("bmId").toString();
            }
        } else if (et == QEvent::MouseMove && m_dragCandidate) {
            auto* me = static_cast<QMouseEvent*>(event);
            if ((me->buttons() & Qt::LeftButton)
                && (me->globalPosition().toPoint() - m_dragStart).manhattanLength() >= QApplication::startDragDistance()) {
                m_dragCandidate = false;
                QDrag* drag = new QDrag(this);
                auto* mime = new QMimeData();
                mime->setData(dragMime, m_dragId.toUtf8());
                drag->setMimeData(mime);
                const QPixmap raw = w->grab();
                if (!raw.isNull()) {
                    QPixmap ghost(raw.size());
                    ghost.fill(Qt::transparent);
                    QPainter gp(&ghost);
                    gp.setOpacity(0.62);
                    gp.drawPixmap(0, 0, raw);
                    gp.end();
                    drag->setPixmap(ghost);
                    const QPoint local = me->position().toPoint();
                    drag->setHotSpot(QPoint(qBound(0, local.x(), qMax(0, ghost.width() - 1)),
                                            qBound(0, local.y(), qMax(0, ghost.height() - 1))));
                }
                drag->exec(Qt::MoveAction);
                return true;
            }
        } else if (et == QEvent::MouseButtonRelease) {
            m_dragCandidate = false;
        } else if (et == QEvent::DragEnter || et == QEvent::DragMove) {
            auto* de = static_cast<QDragMoveEvent*>(event);
            if (de->mimeData() && de->mimeData()->hasFormat(dragMime)) {
                de->acceptProposedAction();
                return true;
            }
        } else if (et == QEvent::Drop) {
            auto* de = static_cast<QDropEvent*>(event);
            if (de->mimeData() && de->mimeData()->hasFormat(dragMime)) {
                const QString dragId = QString::fromUtf8(de->mimeData()->data(dragMime));
                const int targetType = w->property("bmType").toInt();
                if (targetType == 1) {
                    emit reorderRequested(dragId, w->property("bmId").toString(), QString());
                } else {
                    emit reorderRequested(dragId, w->property("bmParent").toString(), w->property("bmId").toString());
                }
                de->acceptProposedAction();
                return true;
            }
        }
    }
    if ((watched == m_inner || watched == m_scroll->viewport()) && (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove)) {
        auto* de = static_cast<QDragMoveEvent*>(event);
        if (de->mimeData() && de->mimeData()->hasFormat(dragMime)) { de->acceptProposedAction(); return true; }
    }
    if ((watched == m_inner || watched == m_scroll->viewport()) && event->type() == QEvent::Drop) {
        auto* de = static_cast<QDropEvent*>(event);
        if (de->mimeData() && de->mimeData()->hasFormat(dragMime)) {
            emit reorderRequested(QString::fromUtf8(de->mimeData()->data(dragMime)), QString(), QString());
            de->acceptProposedAction();
            return true;
        }
    }
    if (w && event->type() == QEvent::MouseButtonRelease && w->property("bmType").isValid()) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() == Qt::MiddleButton && w->property("bmType").toInt() == 0) {
            const QString url = w->property("bmUrl").toString();
            if (!url.isEmpty()) emit openRequested(url, true);
            return true;
        }
    }
    if (w && event->type() == QEvent::ContextMenu && w->property("bmType").isValid()) {
        auto* ce = static_cast<QContextMenuEvent*>(event);
        showItemContextMenu(ce->globalPos(), w->property("bmId").toString());
        return true;
    }
    if (QMenu* menu = qobject_cast<QMenu*>(watched)) {
        if (menu->property("dtBmMenu").toBool() && event->type() == QEvent::ContextMenu) {
            auto* ce = static_cast<QContextMenuEvent*>(event);
            QAction* act = menu->actionAt(menu->mapFromGlobal(ce->globalPos()));
            const QString id = act ? act->data().toString() : QString();
            if (!id.isEmpty()) {
                QMenu* m = menu;
                while (m) {
                    m->hide();
                    m = qobject_cast<QMenu*>(m->parentWidget());
                }
                showItemContextMenu(ce->globalPos(), id);
                return true;
            }
        }
    }
    return PanelWidget::eventFilter(watched, event);
}

/* --------------------------------- FindBar --------------------------------- */

FindBar::FindBar(Theme* theme, QWidget* parent)
    : PanelWidget(theme, parent), m_theme(theme)
{
    setUseSurfaceAlt(false);
    setCorners(0, 0, 0, 0);
    setBorderEdges(false, true, false, false);
    setFixedHeight(38);

    auto* icon = new QLabel(this);
    icon->setObjectName(QStringLiteral("findIcon"));
    icon->setFixedSize(18, 18);
    icon->setAlignment(Qt::AlignCenter);

    m_edit = new TypingLineEdit(this);
    m_edit->setObjectName(QStringLiteral("findEdit"));
    m_edit->setPlaceholderText(I18n::t(QStringLiteral("Найти на странице")));
    m_edit->setFixedHeight(28);
    m_edit->setMinimumWidth(120);
    m_edit->installEventFilter(this);

    m_count = new QLabel(this);
    m_count->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_count->setMinimumWidth(90);
    QFont cf = m_count->font();
    cf.setPixelSize(12);
    m_count->setFont(cf);

    const ThemeColors& c = theme->colors();
    m_prev = new IconButton(QStringLiteral("chevron-up"), c.muted, c.text,
                            I18n::t(QStringLiteral("Предыдущее совпадение (Shift+Enter)")), 16, this);
    m_next = new IconButton(QStringLiteral("chevron-down"), c.muted, c.text,
                            I18n::t(QStringLiteral("Следующее совпадение (Enter)")), 16, this);
    m_close = new IconButton(QStringLiteral("x"), c.muted, c.text,
                             I18n::t(QStringLiteral("Закрыть поиск (Esc)")), 16, this);
    m_prev->setButtonSize(26, 26);
    m_next->setButtonSize(26, 26);
    m_close->setButtonSize(26, 26);

    auto* lay = new QHBoxLayout(this);
    lay->setContentsMargins(12, 0, 8, 0);
    lay->setSpacing(4);
    lay->addWidget(icon);
    lay->addWidget(m_edit, 1);
    lay->addWidget(m_count);
    lay->addWidget(m_prev);
    lay->addWidget(m_next);
    lay->addWidget(m_close);

    connect(m_edit, &QLineEdit::textChanged, this, [this](const QString& t) {
        emit searchRequested(t, false);
    });
    connect(m_prev, &QAbstractButton::clicked, this, [this]() {
        emit searchRequested(m_edit->text(), true);
    });
    connect(m_next, &QAbstractButton::clicked, this, [this]() {
        emit searchRequested(m_edit->text(), false);
    });
    connect(m_close, &QAbstractButton::clicked, this, &FindBar::closed);

    refreshTheme();
}

QString FindBar::text() const
{
    return m_edit ? m_edit->text() : QString();
}

void FindBar::focusEdit()
{
    m_edit->setFocus(Qt::ShortcutFocusReason);
    m_edit->selectAll();
    if (!m_edit->text().isEmpty()) emit searchRequested(m_edit->text(), false);
}

void FindBar::setResult(int total, int active)
{
    if (!m_count) return;
    if (m_edit->text().isEmpty()) {
        m_count->clear();
        return;
    }
    if (total <= 0) {
        m_count->setText(I18n::t(QStringLiteral("Нет совпадений")));
    } else if (active >= 0) {
        m_count->setText(I18n::t(QStringLiteral("%1 из %2")).arg(active + 1).arg(total));
    } else {
        m_count->setText(I18n::t(QStringLiteral("Совпадений: %1")).arg(total));
    }
}

void FindBar::setCompact(bool compact)
{
    if (m_compact == compact) return;
    m_compact = compact;
    setFixedHeight(compact ? 34 : 38);
    m_edit->setFixedHeight(compact ? 26 : 28);
    m_prev->setButtonSize(compact ? 24 : 26, compact ? 24 : 26);
    m_next->setButtonSize(compact ? 24 : 26, compact ? 24 : 26);
    m_close->setButtonSize(compact ? 24 : 26, compact ? 24 : 26);
    refreshTheme();
}

void FindBar::refreshTheme()
{
    if (!m_theme) return;
    const ThemeColors& c = m_theme->colors();
    if (auto* icon = findChild<QLabel*>(QStringLiteral("findIcon"))) {
        icon->setPixmap(Icons::pixmap(QStringLiteral("search"), 15, c.muted));
    }
    m_count->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(hexColor(c.muted)));
    QPalette pal = m_edit->palette();
    pal.setColor(QPalette::Text, c.text);
    pal.setColor(QPalette::PlaceholderText, c.faint);
    pal.setColor(QPalette::Highlight, c.accent);
    pal.setColor(QPalette::HighlightedText, Qt::white);
    m_edit->setPalette(pal);
    m_edit->setTypingAnimationEnabled(m_theme->typingAnimation() && c.animations);
    m_edit->setTypingStyle(m_theme->typingStyle());
    m_edit->setStyleSheet(QStringLiteral(
        "QLineEdit#findEdit { background: transparent; border: none; font-size: %1px; padding: 0 4px; }")
                              .arg(m_compact ? 12 : 13));
    for (IconButton* b : { m_prev, m_next, m_close }) b->setColors(c.muted, c.text);
    update();
}

bool FindBar::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_edit && event->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
            const bool backward = (ke->modifiers() & Qt::ShiftModifier) != 0;
            emit searchRequested(m_edit->text(), backward);
            return true;
        }
        if (ke->key() == Qt::Key_Escape) {
            emit closed();
            return true;
        }
    }
    return PanelWidget::eventFilter(watched, event);
}

/* ------------------------------- DownloadBar ------------------------------- */

DownloadBar::DownloadBar(Theme* theme, DownloadManager* manager, QWidget* parent)
    : PanelWidget(theme, parent), m_theme(theme), m_manager(manager)
{
    setUseSurfaceAlt(true);
    setCorners(0, 0, 0, 0);
    setBorderEdges(true, false, false, false);
    setFixedHeight(44);

    m_icon = new QLabel(this);
    m_icon->setFixedSize(18, 18);
    m_icon->setAlignment(Qt::AlignCenter);

    m_name = new QLabel(this);
    m_name->setMinimumWidth(100);
    m_name->setMaximumWidth(320);
    QFont nf = m_name->font();
    nf.setPixelSize(13);
    nf.setWeight(QFont::Medium);
    m_name->setFont(nf);

    m_progress = new QProgressBar(this);
    m_progress->setObjectName(QStringLiteral("downloadProgress"));
    m_progress->setRange(0, 100);
    m_progress->setValue(0);
    m_progress->setTextVisible(false);
    m_progress->setFixedSize(140, 6);
    m_progress->setFocusPolicy(Qt::NoFocus);

    m_status = new QLabel(this);
    m_status->setMinimumWidth(130);
    QFont sf = m_status->font();
    sf.setPixelSize(12);
    m_status->setFont(sf);

    const ThemeColors& c = theme->colors();
    m_open = new IconButton(QStringLiteral("external"), c.muted, c.text,
                            I18n::t(QStringLiteral("Открыть файл")), 16, this);
    m_pause = new IconButton(QStringLiteral("pause"), c.muted, c.text,
                             I18n::t(QStringLiteral("Пауза")), 16, this);
    m_cancel = new IconButton(QStringLiteral("x"), c.muted, c.danger,
                              I18n::t(QStringLiteral("Отменить загрузку")), 16, this);
    m_close = new IconButton(QStringLiteral("x"), c.muted, c.text,
                             I18n::t(QStringLiteral("Скрыть панель")), 16, this);
    for (IconButton* b : { m_open, m_pause, m_cancel, m_close }) b->setButtonSize(26, 26);

    m_all = new QToolButton(this);
    m_all->setObjectName(QStringLiteral("linkButton"));
    m_all->setText(I18n::t(QStringLiteral("Все загрузки")));
    m_all->setCursor(Qt::PointingHandCursor);
    m_all->setFocusPolicy(Qt::NoFocus);
    m_all->setAutoRaise(true);

    auto* lay = new QHBoxLayout(this);
    lay->setContentsMargins(12, 0, 10, 0);
    lay->setSpacing(8);
    lay->addWidget(m_icon);
    lay->addWidget(m_name);
    lay->addWidget(m_progress);
    lay->addWidget(m_status);
    lay->addStretch(1);
    lay->addWidget(m_open);
    lay->addWidget(m_pause);
    lay->addWidget(m_cancel);
    lay->addWidget(m_all);
    lay->addWidget(m_close);

    connect(m_open, &QAbstractButton::clicked, this, [this]() {
        if (m_manager) m_manager->openDownload(m_currentId);
    });
    connect(m_pause, &QAbstractButton::clicked, this, [this]() {
        if (!m_manager) return;
        const DownloadItem latest = m_manager->latest();
        if (latest.id != m_currentId) return;
        if (latest.paused) m_manager->resumeDownload(m_currentId);
        else m_manager->pauseDownload(m_currentId);
    });
    connect(m_cancel, &QAbstractButton::clicked, this, [this]() {
        if (m_manager) m_manager->cancelDownload(m_currentId);
    });
    connect(m_all, &QToolButton::clicked, this, &DownloadBar::downloadsPageRequested);
    connect(m_close, &QAbstractButton::clicked, this, &DownloadBar::dismissed);

    if (m_manager) {
        connect(m_manager, &DownloadManager::changed, this, [this]() { refresh(); });
        connect(m_manager, &DownloadManager::downloadStarted, this, [this](quint32) { refresh(); });
    }
    refreshTheme();
    refresh();
}

void DownloadBar::refresh()
{
    if (!m_manager) return;
    const QList<DownloadItem>& items = m_manager->items();
    if (items.isEmpty()) return;
    const DownloadItem latest = items.last();
    m_currentId = latest.id;

    const QString name = latest.fileName.isEmpty() ? latest.url : latest.fileName;
    const QFontMetrics fm(m_name->font());
    m_name->setText(fm.elidedText(name, Qt::ElideMiddle, 300));
    m_name->setToolTip(latest.path.isEmpty() ? latest.url : latest.path);

    int pct = 0;
    if (latest.total > 0) pct = static_cast<int>((latest.received * 100) / latest.total);
    else if (latest.state == QWebEngineDownloadRequest::DownloadCompleted) pct = 100;
    pct = qBound(0, pct, 100);
    m_progress->setValue(pct);

    const bool active = latest.state == QWebEngineDownloadRequest::DownloadRequested
                        || latest.state == QWebEngineDownloadRequest::DownloadInProgress;
    QString status;
    switch (latest.state) {
    case QWebEngineDownloadRequest::DownloadRequested:
        status = I18n::t(QStringLiteral("Подготовка…"));
        break;
    case QWebEngineDownloadRequest::DownloadInProgress:
        if (latest.paused) {
            status = I18n::t(QStringLiteral("Пауза · %1%")).arg(pct);
        } else if (latest.total > 0) {
            status = I18n::t(QStringLiteral("%1 · %2 из %3"))
                         .arg(pct)
                         .arg(dt::formatBytes(latest.received), dt::formatBytes(latest.total));
        } else {
            status = QStringLiteral("%1 · %2").arg(pct).arg(dt::formatBytes(latest.received));
        }
        break;
    case QWebEngineDownloadRequest::DownloadCompleted: {
        QString scan;
        if (latest.scanState == 1) scan = I18n::t(QStringLiteral(" · проверка…"));
        else if (latest.scanState == 2) scan = I18n::t(QStringLiteral(" · проверено"));
        else if (latest.scanState == 3) scan = I18n::t(QStringLiteral(" · подозрительный"));
        else if (latest.scanState == 4) scan = I18n::t(QStringLiteral(" · опасно"));
        status = I18n::t(QStringLiteral("Готово · %1%2"))
                     .arg(dt::formatBytes(latest.total > 0 ? latest.total : latest.received), scan);
        break;
    }
    case QWebEngineDownloadRequest::DownloadCancelled:
        status = I18n::t(QStringLiteral("Отменено"));
        break;
    case QWebEngineDownloadRequest::DownloadInterrupted:
        status = latest.reason.isEmpty() ? I18n::t(QStringLiteral("Прервано"))
                                         : I18n::t(QStringLiteral("Прервано: %1")).arg(latest.reason);
        break;
    default:
        status = I18n::t(QStringLiteral("Неизвестно"));
        break;
    }
    const QFontMetrics sfm(m_status->font());
    m_status->setText(sfm.elidedText(status, Qt::ElideRight, 260));
    QString tip = status;
    if (!latest.scanSummary.isEmpty()) tip += QLatin1Char('\n') + latest.scanSummary;
    if (!latest.scanDetails.isEmpty()) tip += QLatin1Char('\n') + latest.scanDetails;
    m_status->setToolTip(tip);
    if (m_theme) {
        const ThemeColors& c = m_theme->colors();
        QColor col = c.muted;
        if (latest.state == QWebEngineDownloadRequest::DownloadCompleted) {
            if (latest.scanState == 4) col = c.danger;
            else if (latest.scanState == 3) col = c.text;
            else if (latest.scanState == 2) col = c.success;
        }
        m_status->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(hexColor(col)));
    }

    m_open->setVisible(latest.state == QWebEngineDownloadRequest::DownloadCompleted
                       && QFileInfo::exists(latest.path));
    const bool inProgress = latest.state == QWebEngineDownloadRequest::DownloadInProgress;
    m_pause->setVisible(inProgress);
    m_pause->setIconName(latest.paused ? QStringLiteral("play") : QStringLiteral("pause"));
    m_pause->setToolTip(latest.paused ? I18n::t(QStringLiteral("Продолжить загрузку")) : I18n::t(QStringLiteral("Приостановить загрузку")));
    m_cancel->setVisible(active && !latest.request.isNull());
}

void DownloadBar::setCompact(bool compact)
{
    if (m_compact == compact) return;
    m_compact = compact;
    setFixedHeight(compact ? 40 : 44);
    for (IconButton* b : { m_open, m_pause, m_cancel, m_close }) {
        b->setButtonSize(compact ? 24 : 26, compact ? 24 : 26);
    }
    refresh();
}

void DownloadBar::refreshTheme()
{
    if (!m_theme) return;
    const ThemeColors& c = m_theme->colors();
    m_icon->setPixmap(Icons::pixmap(QStringLiteral("download"), 16, c.accent));
    m_name->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(hexColor(c.text)));
    m_status->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(hexColor(c.muted)));
    for (IconButton* b : { m_open, m_pause, m_cancel, m_close }) {
        b->setColors(c.muted, b == m_cancel ? c.danger : c.text);
    }
    m_all->setStyleSheet(QStringLiteral(
        "QToolButton#linkButton { color: %1; background: transparent; border: none; "
        "font-size: 12px; padding: 5px 8px; border-radius: 7px; }"
        "QToolButton#linkButton:hover { color: %2; background: rgba(255, 255, 255, 0.07); }")
                             .arg(hexColor(c.accent), hexColor(c.accentHover)));
    update();
}


void Toolbar::setPinnedExtensions(const QList<QPair<QString, QIcon>>& pinned)
{
    for (IconButton* b : m_pinnedButtons) {
        if (b) b->deleteLater();
    }
    m_pinnedButtons.clear();
    if (m_pinnedBox && m_pinnedLayout) {
        while (QLayoutItem* item = m_pinnedLayout->takeAt(0)) {
            if (item->widget()) item->widget()->hide();
            delete item;
        }
        const int btn = m_compact ? 30 : 32;
        for (const auto& entry : pinned) {
            IconButton* b = new IconButton(QStringLiteral("puzzle"), QColor(170, 170, 178), QColor(255, 255, 255),
                                           entry.first, 18, m_pinnedBox);
            if (!entry.second.isNull()) b->setIconPixmap(entry.second.pixmap(18, 18));
            b->setButtonSize(btn, btn);
            b->setIconSize(m_compact ? 17 : 18);
            connect(b, &QAbstractButton::clicked, this, [this, id = entry.first]() { emit extensionActionRequested(id); });
            m_pinnedLayout->addWidget(b);
            m_pinnedButtons.append(b);
            b->show();
        }
        m_pinnedBox->setVisible(!m_pinnedButtons.isEmpty());
    }
}
