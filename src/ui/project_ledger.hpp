#pragma once

#include "core/layer.hpp"
#include "formats/metadata/xmp.hpp"
#include "ui/app_settings.hpp"
#include "support/network_path.hpp"
#include "ui/edit_session_clock.hpp"
#include "ui/localization.hpp"
#include "ui/theme_qss.hpp"
#include <QtWidgets>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QUuid>
#include <optional>
#include <functional>

namespace patchy::ui::project_ledger {

inline constexpr std::string_view kNamespace = "https://github.com/ikun2027/Patchy-Pro/ns/1.0/";
inline constexpr std::string_view kProperty = "ProjectOrder";
inline constexpr auto kLocalOrders = "studio/ledger/orders";

inline QString label(const char* chinese, const char* english) {
  return QString::fromUtf8(LocalizationManager::instance().current_language().startsWith("zh") ? chinese : english);
}

inline std::optional<qint64> inputAmount(QString text) {
  text = text.trimmed().remove(u',').remove(u'，').remove(u'¥').remove(u'￥');
  static const QRegularExpression valid(QStringLiteral(R"(^[0-9]{1,10}(?:\.[0-9]{1,2})?$)"));
  if (!valid.match(text).hasMatch()) return {};
  const auto whole = text.section(u'.',0,0).toLongLong();
  const auto fraction = text.contains(u'.') ? text.section(u'.',1,1).leftJustified(2,u'0').toLongLong() : 0;
  return whole * 100 + fraction;
}

inline QString units(qint64 minor) {
  const auto absolute = minor<0 ? quint64(-(minor+1))+1 : quint64(minor);
  return (minor<0 ? QStringLiteral("-") : QString())+QString::number(absolute/100)+
      (absolute%100 ? QStringLiteral(".%1").arg(int(absolute%100),2,10,QChar('0')) : QString());
}

inline QString money(qint64 amount, const QString& currency) {
  return (currency=="CNY" ? QStringLiteral("¥") : currency+" ")+units(amount);
}

inline QString currency(const QJsonObject& order) {
  return order.value("currency").toString(QStringLiteral("CNY"));
}

inline QJsonObject orders() {
  return QJsonDocument::fromJson(app_settings().value(kLocalOrders).toByteArray()).object();
}

inline QJsonObject fromPacket(const metadata::XmpPacket& packet) {
  return QJsonDocument::fromJson(QByteArray::fromStdString(packet.text(kNamespace,kProperty))).object();
}

template <typename FileInfo>
QJsonObject forDocument(const FileInfo& info) {
  if (!info.xmp) return {};
  const auto packet=metadata::parse_xmp(*info.xmp);
  if (!packet) return {};
  const auto stored=fromPacket(*packet);
  const auto id=stored["id"].toString();
  if (id.isEmpty()) return {};
  const auto local=orders().value(id).toObject();
  return local.isEmpty() ? stored : local;
}

template <typename FileInfo>
bool store(FileInfo& info, QJsonObject order, bool updateLocal = true) {
  if (order["id"].toString().isEmpty()) order["id"]=QUuid::createUuid().toString(QUuid::WithoutBraces);
  auto packet=info.xmp ? metadata::parse_xmp(*info.xmp) : std::optional<metadata::XmpPacket>{metadata::XmpPacket{}};
  if (!packet) return false;
  packet->prefixes.try_emplace(std::string(kNamespace),"patchy");
  const auto data=QJsonDocument(order).toJson(QJsonDocument::Compact);
  packet->set_simple(kNamespace,kProperty,data.toStdString());
  const auto xml=metadata::serialize_xmp(*packet);
  info.xmp=std::make_shared<const std::vector<std::uint8_t>>(xml.begin(),xml.end());
  if (updateLocal) {
    auto list=orders();
    list[order["id"].toString()]=order;
    app_settings().setValue(kLocalOrders,QJsonDocument(list).toJson(QJsonDocument::Compact));
  }
  return true;
}

inline int countEditableTextLayers(const std::vector<Layer>& layers) {
  int count = 0;
  for (const auto& layer : layers) {
    if (layer.kind() == LayerKind::Text) ++count;
    count += countEditableTextLayers(layer.children());
  }
  return count;
}

template <typename FileInfo>
void updateProjectTiming(const FileInfo& info, const QString& path, const EditSessionClock& clock,
                         std::optional<int> textLayerCount = {}) {
  auto order = forDocument(info);
  if (order.isEmpty()) return;
  if (!path.isEmpty() && (EditSessionClock::isPsd(path) || !EditSessionClock::isPsd(order["path"].toString()))) {
    order["path"] = path;
    order["project"] = QFileInfo(path).fileName();
  }
  if (order["started"].toString().isEmpty()) order["started"] = clock.start.toString(Qt::ISODate);
  order["ended"] = QDateTime::currentDateTime().toString(Qt::ISODate);
  order["editMs"] = clock.total();
  if (textLayerCount) order["textLayerCount"] = *textLayerCount;
  auto list = orders();
  list[order["id"].toString()] = order;
  app_settings().setValue(kLocalOrders, QJsonDocument(list).toJson(QJsonDocument::Compact));
}

inline bool paymentKind(const QString& kind) {
  return kind=="payment" || kind=="deposit" || kind=="balance" || kind=="refund";
}

inline qint64 signedPayment(const QJsonObject& payment) {
  const auto amount=std::clamp<qint64>(payment["minor"].toInteger(),0,999999999999);
  return payment["kind"].toString()=="refund" ? -amount : amount;
}

inline QString kindLabel(const QString& kind) {
  if (kind=="deposit") return label("定金","Deposit");
  if (kind=="balance") return label("尾款","Balance");
  if (kind=="pending") return label("待收款","Pending");
  if (kind=="refund") return label("退款","Refund");
  return label("到账","Payment");
}

inline QString fileStem(QString stem,const QJsonObject& order) {
  if (order.isEmpty()) return {};
  static const QRegularExpression existing(QStringLiteral(
      R"( · 客户 [^·]+(?= · (?:收费|净赚) |$)| · (?:收费|净赚) (?:¥|[A-Z]{3} )-?[0-9.]+(?= · |$))"));
  stem=stem.remove(existing).trimmed();
  auto nickname=order["customer"].toString().simplified().left(40);
  nickname.replace(QRegularExpression(QStringLiteral(R"([<>:"/\\|?*·])")),QStringLiteral(" "));
  if (!nickname.isEmpty()) stem+=QStringLiteral(" · 客户 ")+nickname;
  const auto iso=currency(order);
  if (order["fee"].isDouble()) stem+=QStringLiteral(" · 收费 ")+money(order["fee"].toInteger(),iso);
  qint64 paid=0;
  bool hasPaid=false;
  for (const auto& item : order["payments"].toArray()) {
    const auto payment=item.toObject();
    if (payment["currency"].toString()!=iso || !paymentKind(payment["kind"].toString())) continue;
    paid+=signedPayment(payment);
    hasPaid=true;
  }
  if (hasPaid) stem+=QStringLiteral(" · 净赚 ")+money(paid-order["cost"].toInteger(),iso);
  return stem;
}

inline std::optional<QJsonObject> edit(QWidget* parent,QJsonObject order,const QJsonObject& extracted = {}) {
  QDialog dialog(parent);
  dialog.setWindowTitle(label("项目账本","Project ledger"));
  dialog.setObjectName(QStringLiteral("projectLedgerEdit"));
  dialog.resize(660,520);
  set_themed_style(dialog,QStringLiteral(
      "QDialog#projectLedgerEdit{background:@panel_bg;} QLabel{color:@text_primary;}"
      "QTableWidget{background:@field_bg_large;color:@text_primary;border:1px solid @field_border;}"));
  auto* body=new QVBoxLayout(&dialog);
  auto* form=new QFormLayout;
  body->addLayout(form);
  auto suggested=[&](const char* key) {
    const auto proposal=extracted.value(key).toString().trimmed();
    return proposal.isEmpty() ? order.value(key).toString() : proposal;
  };
  auto* customer=new QLineEdit(suggested("customer"),&dialog);
  auto* project=new QLineEdit(suggested("project"),&dialog);
  auto* fee=new QLineEdit(!extracted["fee"].toString().trimmed().isEmpty() ? extracted["fee"].toString() :
      order["fee"].isDouble() ? units(order["fee"].toInteger()) : QString(),&dialog);
  const auto orderCurrency = currency(order);
  auto* costs=new QLineEdit(order["cost"].isDouble()?units(order["cost"].toInteger()):QString(),&dialog);
  auto* stage=new QLineEdit(suggested("stage"),&dialog);
  auto* requirements=new QPlainTextEdit(suggested("requirements"),&dialog);
  requirements->setFixedHeight(68);
  form->addRow(label("客户昵称","Customer"),customer);
  form->addRow(label("项目简称","Project"),project);
  form->addRow(label("订单金额（¥）","Order amount (¥)"),fee);
  form->addRow(label("直接成本","Direct cost"),costs);
  form->addRow(label("进度或里程","Milestone"),stage);
  form->addRow(label("项目需求","Requirements"),requirements);
  const auto review=extracted["review"].toString();
  if (!review.isEmpty()) {
    auto* note=new QLabel(review.left(500),&dialog);
    note->setTextFormat(Qt::PlainText);note->setWordWrap(true);
    body->addWidget(note);
  }
  auto* table=new QTableWidget(0,4,&dialog);
  table->setColumnHidden(3,true);
  table->setObjectName("ledgerPaymentEditor");
  table->setHorizontalHeaderLabels({label("日期","Date"),label("类型","Kind"),label("金额（¥）","Amount (¥)"),label("币种","Currency")});
  table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  table->verticalHeader()->hide();
  body->addWidget(table,1);
  const auto insert=[&](const QJsonObject& payment) {
    const int row=table->rowCount();
    table->insertRow(row);
    auto* date=new QTableWidgetItem(payment["date"].toString());
    date->setToolTip(payment["evidence"].toString());
    date->setData(Qt::UserRole,payment["evidence"].toString().left(180));
    table->setItem(row,0,date);
    auto* type=new QComboBox(table);
    for (const QString& key : {QStringLiteral("payment"),QStringLiteral("deposit"),QStringLiteral("balance"),QStringLiteral("refund"),QStringLiteral("pending")})
      type->addItem(kindLabel(key),key);
    type->setCurrentIndex(std::max(0,type->findData(payment["kind"].toString())));
    table->setCellWidget(row,1,type);
    table->setItem(row,2,new QTableWidgetItem(payment["minor"].isDouble() ? units(payment["minor"].toInteger()) : QString()));
    auto* currencyCell = new QTableWidgetItem(payment["currency"].toString("CNY"));
    currencyCell->setFlags(currencyCell->flags() & ~Qt::ItemIsEditable);
    table->setItem(row,3,currencyCell);
  };
  QSet<QString> existing;
  const auto key=[](const QJsonObject& pay) {
    return pay["date"].toString()+"|"+pay["currency"].toString()+"|"+pay["kind"].toString()+"|"+QString::number(pay["minor"].toInteger());
  };
  for (const auto& item : order["payments"].toArray()) { const auto row=item.toObject();existing.insert(key(row));insert(row); }
  for (const auto& item : extracted["payments"].toArray()) {
    auto row=item.toObject();
    const auto amount=inputAmount(row["amount"].toString());
    if (row["currency"].toString("CNY") != "CNY" || !amount || (!paymentKind(row["kind"].toString()) && row["kind"].toString()!="pending")) continue;
    row["minor"]=*amount;
    if (!existing.contains(key(row))) {existing.insert(key(row));insert(row);}
  }
  auto* tools=new QHBoxLayout;body->addLayout(tools);
  auto* add=new QPushButton(label("添加收款","Add payment"),&dialog);
  auto* remove=new QPushButton(label("移除选中","Remove selected"),&dialog);
  tools->addWidget(add);tools->addWidget(remove);tools->addStretch();
  QObject::connect(add,&QPushButton::clicked,&dialog,[&] {insert({{"date",QDate::currentDate().toString(Qt::ISODate)}});});
  QObject::connect(remove,&QPushButton::clicked,&dialog,[table]{if(table->currentRow()>=0)table->removeRow(table->currentRow());});
  auto* error=new QLabel(&dialog);error->setWordWrap(true);body->addWidget(error);
  auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);body->addWidget(buttons);
  QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,[&] {
    const auto code = orderCurrency;
    const auto price=inputAmount(fee->text());
    const auto cost=inputAmount(costs->text());
    static const QRegularExpression validCurrency(QStringLiteral("^[A-Z]{3}$"));
    if (!validCurrency.match(code).hasMatch() || (!fee->text().trimmed().isEmpty() && !price) ||
        (!costs->text().trimmed().isEmpty() && !cost)) {
      error->setText(label("请核对金额和三字母币种。","Check the amounts and three-letter currency."));return;
    }
    QJsonArray payments;
    for (int row=0;row<table->rowCount();++row) {
      const auto date=table->item(row,0)->text().trimmed();
      const auto amount=inputAmount(table->item(row,2)->text());
      const auto paymentCurrency=table->item(row,3)->text().trimmed().toUpper();
      const auto evidence=table->item(row,0)->data(Qt::UserRole).toString();
      const auto kind=static_cast<QComboBox*>(table->cellWidget(row,1))->currentData().toString();
      if (!amount || !validCurrency.match(paymentCurrency).hasMatch() ||
          (!date.isEmpty() && !QDate::fromString(date,Qt::ISODate).isValid())) {
        error->setText(label("请核对收款金额、币种和日期（年-月-日）。",
                             "Check payment amounts, currency, and date (YYYY-MM-DD)."));return;
      }
      payments.append(QJsonObject{{"date",date},{"kind",kind},{"minor",*amount},{"currency",paymentCurrency},{"evidence",evidence}});
    }
    order["customer"]=customer->text().trimmed().left(150);
    order["project"]=project->text().trimmed().left(150);
    order["currency"]=code;
    if (price) order["fee"]=*price; else order.remove("fee");
    if (cost) order["cost"]=*cost; else order.remove("cost");
    order["stage"]=stage->text().trimmed().left(150);
    order["requirements"]=requirements->toPlainText().trimmed().left(6000);
    order["payments"]=payments;
    dialog.accept();
  });
  if (dialog.exec()!=QDialog::Accepted) return {};
  return order;
}

class LedgerColumnHeader final : public QHeaderView {
 public:
  explicit LedgerColumnHeader(QWidget* parent) : QHeaderView(Qt::Horizontal, parent) {
    viewport()->setMouseTracking(true);
  }

 protected:
  void mouseMoveEvent(QMouseEvent* event) override {
    QHeaderView::mouseMoveEvent(event);
    int boundary = -1;
    const int x = event->position().toPoint().x();
    const int section = logicalIndexAt(x);
    if (section >= 0 && (viewport()->cursor().shape() == Qt::SplitHCursor ||
                         cursor().shape() == Qt::SplitHCursor)) {
      const int left = sectionViewportPosition(section);
      const int right = left + sectionSize(section);
      boundary = x - left < right - x ? left : right;
    }
    setHandle(boundary);
  }

  bool viewportEvent(QEvent* event) override {
    if (event->type() == QEvent::Leave) setHandle(-1);
    return QHeaderView::viewportEvent(event);
  }

  void paintEvent(QPaintEvent* event) override {
    QHeaderView::paintEvent(event);
    if (handle_ < 0) return;
    QPainter painter(viewport());
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(theme().accent, 2, Qt::SolidLine, Qt::RoundCap));
    const int x = std::clamp(handle_, 1, viewport()->width() - 1);
    painter.drawLine(x, 4, x, height() - 5);
  }

 private:
  void setHandle(int boundary) {
    if (boundary == handle_) return;
    handle_ = boundary;
    viewport()->update();
  }

  int handle_ = -1;
};

class LedgerDashboard final : public QFrame {
 public:
  using QFrame::QFrame;
  std::function<void()> retranslate;
};

inline constexpr int kLedgerEditorTextRole = Qt::UserRole + 1;

class LedgerCellEditor final : public QStyledItemDelegate {
 public:
  using QStyledItemDelegate::QStyledItemDelegate;
  std::function<bool(const QModelIndex&, const QString&)> save;
  [[nodiscard]] bool editing() const { return editor_ && editor_->isVisible(); }

  QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem&, const QModelIndex&) const override {
    auto* edit = new QLineEdit(parent);
    edit->setObjectName(QStringLiteral("welcomeIncomeCellEditor"));
    edit->setFrame(false);
    editor_ = edit;
    return edit;
  }

  void setEditorData(QWidget* editor, const QModelIndex& index) const override {
    auto* field = static_cast<QLineEdit*>(editor);
    field->setAlignment(Qt::AlignCenter);
    field->setText(index.data(kLedgerEditorTextRole).toString());
    field->selectAll();
  }

  void setModelData(QWidget* editor, QAbstractItemModel*, const QModelIndex& index) const override {
    if (save) save(index, static_cast<QLineEdit*>(editor)->text().trimmed());
  }

 private:
  mutable QPointer<QLineEdit> editor_;
};

inline LedgerDashboard* dashboard(QWidget* parent) {
  auto* card=new LedgerDashboard(parent);
  card->setObjectName(QStringLiteral("welcomeProjectLedger"));
  set_themed_style(*card,QStringLiteral(
      "QFrame#welcomeProjectLedger{background:@panel_inset_bg;border:1px solid @field_border;border-radius:8px;}"
      "QLabel{color:@text_primary;}"));
  auto* top=new QVBoxLayout(card);
  top->setContentsMargins(9,6,9,6);
  auto* toggle=new QToolButton(card);
  toggle->setObjectName("welcomeIncomeToday");
  toggle->setCheckable(true);
  toggle->setAutoRaise(true);
  top->addWidget(toggle,0,Qt::AlignLeft);
  auto* content=new QWidget(card);
  auto* columns = new QHBoxLayout(content);
  columns->setContentsMargins(0, 4, 0, 0);
  columns->setSpacing(12);
  auto* calendarPanel = new QWidget(content);
  auto* calendarLayout = new QVBoxLayout(calendarPanel);
  calendarLayout->setContentsMargins(0, 0, 0, 0);
  auto* date = new QCalendarWidget(calendarPanel);
  date->setObjectName("welcomeIncomeCalendar");
  date->setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);
  date->setSelectedDate(QDate::currentDate());
  for (auto* nav:date->findChildren<QToolButton*>()) {
    const auto name=nav->objectName();
    if (name=="qt_calendar_prevmonth" || name=="qt_calendar_nextmonth") {
      nav->setIcon(QIcon());
      nav->setArrowType(name=="qt_calendar_prevmonth" ? Qt::LeftArrow : Qt::RightArrow);
    }
    set_themed_style(*nav,QStringLiteral("QToolButton{background:transparent;border:0;padding:3px 6px;} QToolButton:hover{background:@button_hover_bg;}"));
  }
  auto* todayButton = new QPushButton(calendarPanel);
  auto* projectCount = new QLabel(calendarPanel);
  calendarLayout->addWidget(date);
  calendarLayout->addWidget(todayButton);
  calendarLayout->addWidget(projectCount);
  calendarLayout->addStretch();
  columns->addWidget(calendarPanel);
  auto* results = new QWidget(content);
  auto* layout = new QVBoxLayout(results);
  layout->setContentsMargins(0, 0, 0, 0);
  columns->addWidget(results, 1);
  auto* controls = new QHBoxLayout;
  auto* copy = new QPushButton(label("复制汇总", "Copy summary"), results);
  auto* summary=new QLabel(content);
  summary->setTextFormat(Qt::PlainText);
  summary->setWordWrap(true);
  controls->addWidget(summary, 1);
  controls->addWidget(copy);
  layout->addLayout(controls);
  auto* table = new QTableWidget(0, 8, results);
  table->setObjectName("welcomeIncomeOrders");
  table->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
  auto* cell_editor = new LedgerCellEditor(table);
  table->setItemDelegate(cell_editor);
  table->setSelectionBehavior(QAbstractItemView::SelectRows);
  table->setAlternatingRowColors(true);
  table->setShowGrid(false);
  table->setTextElideMode(Qt::ElideMiddle);
  table->setWordWrap(false);
  table->verticalHeader()->hide();
  auto* header = new LedgerColumnHeader(table);
  table->setHorizontalHeader(header);
  table->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
  header->setSectionResizeMode(QHeaderView::Interactive);
  header->setMinimumSectionSize(56);
  header->setStretchLastSection(false);
  constexpr int defaultWidths[]{82, 195, 102, 102, 102, 100, 114, 90};
  constexpr auto widthSetting = "studio/ledger/columnWidths";
  const auto storedWidths = app_settings().value(widthSetting).toList();
  for (int column = 0; column < table->columnCount(); ++column) {
    const int width = storedWidths.value(column, defaultWidths[column]).toInt();
    header->resizeSection(column, std::clamp(width, header->minimumSectionSize(), header->maximumSectionSize()));
  }
  QObject::connect(header, &QHeaderView::sectionResized, card, [header, widthSetting] {
    QVariantList widths;
    for (int column = 0; column < header->count(); ++column) widths.append(header->sectionSize(column));
    app_settings().setValue(widthSetting, widths);
  });
  header->setDefaultAlignment(Qt::AlignCenter);
  set_themed_style(*table, QStringLiteral(
      "QTableWidget {background:@field_bg;alternate-background-color:@panel_inset_bg;color:@text_primary;"
      "border:0;selection-background-color:@tab_selected_bg;selection-color:@text_primary;}"
      "QHeaderView::section {background:@panel_bg;color:@text_secondary;border:0;padding:4px 8px;}"));
  auto* edit_feedback = new QLabel(results);
  edit_feedback->setObjectName(QStringLiteral("welcomeIncomeEditFeedback"));
  edit_feedback->setWordWrap(true);
  edit_feedback->hide();
  layout->addWidget(edit_feedback);
  layout->addWidget(table);
  top->addWidget(content);
  content->hide();
  const auto headings = [] {
    return QStringList{label("客户","Customer"),label("项目","Project"),label("订单金额","Order amount"),
      label("开始时间","Started"),label("结束时间","Ended"),label("累计用时","Editing time"),
      label("折算时薪","Hourly equivalent"), label("文字图层","Text layers")};
  };
  const auto rate = [](double cents, double milliseconds) {
    if (milliseconds <= 0) return QStringLiteral("—");
    return QStringLiteral("¥%1").arg(QLocale().toString(cents * 36000. / milliseconds, 'f', 2)) +
        label("/小时","/h");
  };
  const auto savedKeys = QStringList{"customer", "projectOverride", "fee", "startedOverride",
      "endedOverride", "editMsOverride", QString{}, "textLayerCountOverride"};
  const auto refresh = [=] {
    qint64 dailyIncome = 0, monthlyIncome = 0, selectedFees = 0;
    double timedFees = 0, timedMilliseconds = 0;
    QStringList copyRows;
    const auto list = orders();
    const QDate today = QDate::currentDate();
    const auto shown = date->selectedDate().toString(Qt::ISODate);
    const auto now = QDateTime::currentDateTime();
    table->setRowCount(0);
    for (const auto& entry : list) {
      const auto order = entry.toObject();
      if (currency(order) != QStringLiteral("CNY")) continue;
      bool receivedOnDate = false;
      for (const auto& item : order["payments"].toArray()) {
        const auto payment = item.toObject();
        if (!paymentKind(payment["kind"].toString()) || payment["currency"].toString("CNY") != "CNY") continue;
        const QDate day = QDate::fromString(payment["date"].toString(), Qt::ISODate);
        const qint64 amount = signedPayment(payment);
        if (day == today) dailyIncome += amount;
        if (day.year() == today.year() && day.month() == today.month()) monthlyIncome += amount;
        receivedOnDate |= payment["date"].toString() == shown;
      }
      const auto created = order["date"].toString();
      if (!receivedOnDate && created != shown) continue;
      const bool hasFee = order["fee"].isDouble();
      const qint64 cents = order["fee"].toInteger();
      if (hasFee && created == shown) selectedFees += cents;
      const auto rawPath = order["path"].toString();
      const auto path = QDir::isAbsolutePath(rawPath) &&
          classify_path_location(rawPath.toUtf8().toStdString()).kind == PathLocationKind::Local ? rawPath : QString{};
      const auto cached = path.isEmpty() ? QVariantList{} :
          app_settings().value(EditSessionClock::checkpointKey(path)).toList();
      const auto duration = order["editMsOverride"].isDouble() ? order["editMsOverride"].toInteger()
          : std::max(order["editMs"].toInteger(), cached.value(0).toLongLong());
      if (hasFee && duration > 0) {
        timedFees += cents;
        timedMilliseconds += duration;
      }
      const auto displayTime = [&now](const QJsonValue& value) {
        const auto time = QDateTime::fromString(value.toString(), Qt::ISODate);
        if (!time.isValid()) return QStringLiteral("—");
        return time.toString(time.date() == now.date() ? "HH:mm:ss" : "MM-dd HH:mm");
      };
      const auto project = order["projectOverride"].toString(order["project"].toString());
      const auto textLayers = order.contains("textLayerCountOverride") ? order["textLayerCountOverride"] : order["textLayerCount"];
      const QStringList row{order["customer"].toString(), project,
        hasFee ? money(cents,"CNY") : QStringLiteral("—"),
        displayTime(order.value("startedOverride").isString() ? order["startedOverride"] : order["started"]),
        displayTime(order.value("endedOverride").isString() ? order["endedOverride"] : order["ended"]),
        duration > 0 ? EditSessionClock::duration(duration) : QStringLiteral("—"),
        hasFee ? rate(cents, duration) : QStringLiteral("—"),
        textLayers.isDouble() ? QString::number(textLayers.toInt()) : QStringLiteral("—")};
      const int r = table->rowCount();
      table->insertRow(r);
      for (int i = 0; i < row.size(); ++i) {
        auto* cell = new QTableWidgetItem(row.at(i));
        cell->setTextAlignment(Qt::AlignCenter);
        cell->setData(Qt::UserRole, order["id"].toString());
        if (i == 6) cell->setFlags(cell->flags() & ~Qt::ItemIsEditable);
        auto editValue = row.at(i);
        if (i == 2) editValue = hasFee ? units(cents) : QString{};
        if (i == 3 || i == 4) {
          const auto base = i == 3 ? "started" : "ended";
          const auto timestamp = order.value(savedKeys[i]).toString(order.value(base).toString());
          editValue = QDateTime::fromString(timestamp, Qt::ISODate).toString(Qt::ISODate);
        }
        if (i == 5) editValue = duration > 0 ? EditSessionClock::duration(duration) : QString{};
        if (i == 7 && !textLayers.isDouble()) editValue.clear();
        cell->setData(kLedgerEditorTextRole, editValue);
        cell->setToolTip(i == 1 && !path.isEmpty() ? path : row.at(i));
        table->setItem(r, i, cell);
      }
      copyRows.append(row.join(u'\t'));
    }
    toggle->setText(label("今日收入 ","Today's income ")+money(dailyIncome,"CNY")+
        label("  ·  本月收入 ","  ·  This month ")+money(monthlyIncome,"CNY")+(toggle->isChecked()?"  ⌃":"  ⌄"));
    projectCount->setText(label("当日项目 %1", "%1 projects on this date").arg(table->rowCount()));
    summary->setText(label("订单金额 ","Order amount ")+money(selectedFees,"CNY")+
        label("  ·  平均时薪 ","  ·  Average hourly rate ")+rate(timedFees,timedMilliseconds));
    summary->setToolTip(label("平均时薪按有金额与耗时的项目合计计算：订单金额合计 ÷ 累计用时。",
        "Average hourly rate divides combined amounts by combined time for projects with both values."));
    table->setMinimumHeight(std::min(455,header->height()+std::max(2,table->rowCount())*
        table->verticalHeader()->defaultSectionSize()+5));
    copy->setProperty("ledgerText",shown+" · "+summary->text()+"\n"+headings().join(u'\t')+"\n"+copyRows.join(u'\n'));
  };
  card->retranslate=[=] {
    copy->setText(label("复制汇总","Copy summary"));
    todayButton->setText(label("回到今天","Today"));
    table->setHorizontalHeaderLabels(headings());
    refresh();
  };
  QObject::connect(toggle,&QToolButton::toggled,card,[=](bool open){content->setVisible(open);refresh();});
  QObject::connect(date, &QCalendarWidget::selectionChanged, card, refresh);
  QObject::connect(todayButton, &QPushButton::clicked, card, [date] {
    date->setSelectedDate(QDate::currentDate());
  for (auto* nav:date->findChildren<QToolButton*>()) {
    const auto name=nav->objectName();
    if (name=="qt_calendar_prevmonth" || name=="qt_calendar_nextmonth") {
      nav->setIcon(QIcon());
      nav->setArrowType(name=="qt_calendar_prevmonth" ? Qt::LeftArrow : Qt::RightArrow);
    }
    set_themed_style(*nav,QStringLiteral("QToolButton{background:transparent;border:0;padding:3px 6px;} QToolButton:hover{background:@button_hover_bg;}"));
  }
    date->showSelectedDate();
  });
  cell_editor->save = [=](const QModelIndex& cell, const QString& text) {
    const int column = cell.column();
    if (!cell.isValid() || column < 0 || column >= savedKeys.size() || savedKeys[column].isEmpty()) return false;
    const auto id = cell.data(Qt::UserRole).toString();
    auto latest = orders();
    auto edited = latest.value(id).toObject();
    if (edited.isEmpty()) return false;
    const auto key = savedKeys[column];
    bool valid = true;
    if (text.isEmpty()) {
      edited.remove(key);
    } else if (column == 2) {
      const auto amount = inputAmount(text);
      valid = amount.has_value();
      if (valid) edited[key] = *amount;
    } else if (column == 3 || column == 4) {
      auto timestamp = QDateTime::fromString(text, Qt::ISODate);
      if (!timestamp.isValid()) {
        const auto time = QTime::fromString(text, text.count(u':') == 1 ? "H:mm" : "H:mm:ss");
        const auto stored = QDateTime::fromString(cell.data(kLedgerEditorTextRole).toString(), Qt::ISODate);
        if (time.isValid()) {
          timestamp = stored.isValid() ? stored : QDateTime(date->selectedDate(), time);
          timestamp.setTime(time);
        }
      }
      valid = timestamp.isValid();
      if (valid) edited[key] = timestamp.toString(Qt::ISODate);
    } else if (column == 5 || column == 7) {
      auto amount = text.toLongLong(&valid);
      if (column==5 && text.contains(':')) {
        const auto parts=text.split(':');
        static const QRegularExpression durationPattern(QStringLiteral("^[0-9]{1,9}:[0-5][0-9]:[0-5][0-9]$"));
        valid=durationPattern.match(text).hasMatch();
        if (valid) amount=parts[0].toLongLong()*3600+parts[1].toInt()*60+parts[2].toInt();
      }
      valid = valid && amount >= 0 && amount <= 999999999;
      if (valid) edited[key] = column == 5 ? amount * 1000 : amount;
    } else {
      edited[key] = text;
    }
    if (!valid) {
      const auto message = column == 5 ? label("请用 时:分:秒 填写，留空恢复自动。", "Enter hours:minutes:seconds. Clear the field to use recorded time.") :
          column == 7 ? label("请输入非负整数，留空恢复自动。", "Enter a non-negative integer or clear to use the automatic count.") :
          column == 3 || column == 4 ? label("请输入 HH:mm 或 HH:mm:ss。", "Enter HH:mm or HH:mm:ss.") :
          label("请输入有效金额，最多两位小数。", "Enter an amount with up to two decimal places.");
      edit_feedback->setText(message);
      edit_feedback->show();
      return false;
    }
    edit_feedback->hide();
    // An unedited value must not turn automatically tracked fields into manual overrides.
    if (!text.isEmpty() && text == cell.data(kLedgerEditorTextRole).toString()) return true;
    latest[id] = edited;
    const auto blob = QJsonDocument(latest).toJson(QJsonDocument::Compact);
    app_settings().setValue(kLocalOrders, blob);
    const auto row = cell.row();
    QTimer::singleShot(0, card, [=] {
      card->setProperty("ledgerSnapshot", blob);
      refresh();
      if (table->rowCount() > row) table->setCurrentCell(row, column);
    });
    return true;
  };
  QObject::connect(copy,&QPushButton::clicked,card,[copy]{QApplication::clipboard()->setText(copy->property("ledgerText").toString());});
  auto* update=new QTimer(card);
  update->setInterval(1000);
  QObject::connect(update,&QTimer::timeout,card,[=] {
    if (!card->isVisible() || cell_editor->editing()) return;
    const auto raw=app_settings().value(kLocalOrders).toByteArray();
    const auto today=QDate::currentDate();
    if (raw==card->property("ledgerSnapshot").toByteArray() && today==card->property("ledgerToday").toDate()) return;
    if (date->selectedDate()==card->property("ledgerToday").toDate()) date->setSelectedDate(today);
    card->setProperty("ledgerSnapshot",raw);card->setProperty("ledgerToday",today);
    refresh();
  });
  update->start();
  card->retranslate();
  return card;
}
}
