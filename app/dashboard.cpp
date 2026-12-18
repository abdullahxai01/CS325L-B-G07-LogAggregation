#include "dashboard.h"
#include "../common/ipc.h"
#include <QtConcurrent/QtConcurrentRun>
#include <QFileDialog>
#include <QHeaderView>
#include <QBoxLayout>
#include <QPainter>

class Chart : public QLabel {
public:
    void mousePressEvent(QMouseEvent*) override {
        if (pixmap().isNull()) return;
        auto view = new QDialog(this);
        view->setAttribute(Qt::WA_DeleteOnClose);
        view->setWindowTitle("B7   /   Experiment results");
        auto layout = new QVBoxLayout(view);
        auto full = new QLabel;
        full->setPixmap(pixmap());
        full->setAlignment(Qt::AlignCenter);
        layout->addWidget(full);
        view->resize(980,580);
        view->show();
    }
    void paintEvent(QPaintEvent *event) override {
        auto image = pixmap();
        if (image.isNull()) return QLabel::paintEvent(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        QRect area(QPoint(),image.size().scaled(size(),Qt::KeepAspectRatio));
        area.moveCenter(rect().center());
        painter.drawPixmap(area,image);
    }
};

static QHBoxLayout* row(std::initializer_list<QWidget*> items)
{
    auto layout = new QHBoxLayout;
    for (auto widget : items) layout->addWidget(widget);
    return layout;
}

static QTableWidget* table()
{
    auto t = new QTableWidget(0,4);
    t->setHorizontalHeaderLabels({"Record ID","Timestamp (Unix)","Severity","Message"});
    t->horizontalHeader()->setStretchLastSection(true);
    t->setColumnWidth(1,150);
    t->verticalHeader()->hide();
    t->verticalHeader()->setDefaultSectionSize(26);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setAlternatingRowColors(true);
    return t;
}

static void append(QTableWidget *t, const QList<QStringList>& rows)
{
    t->setUpdatesEnabled(false);
    for (const auto& fields : rows) {
        if (t->rowCount() == 200) t->removeRow(0);
        int index = t->rowCount();
        t->insertRow(index);
        for (int i=0; i<4; ++i) {
            auto item = new QTableWidgetItem(fields[i]);
            if (fields[2]=="CRITICAL") item->setForeground(QColor("#b12a3f"));
            t->setItem(index,i,item);
        }
    }
    t->setUpdatesEnabled(true);
}

void Dashboard::renderRows()
{
    for (auto t : {parsed,alerts}) {
        auto& rows = t==parsed ? previews : warnings;
        if (rows.empty()) continue;
        append(t, rows);
        t->scrollToBottom();
        rows.clear();
    }
}

Dashboard::Dashboard()
{
    setWindowTitle("Log Aggregation Pipeline — B7");
    resize(1190,820);
    setStyleSheet(R"(
        QWidget { color:#18334b; font: 14px "DejaVu Sans"; }
        Dashboard, QWidget#root { background:#eff4f8; }
        QLabel#heading { font-size:22px; font-weight:bold; }
        QLabel#number { font-size:23px; font-weight:bold; color:#106b65; }
        QLabel#status { color:#155c68; font-weight:bold; padding:6px; }
        QFrame#card, QTabWidget::pane { background:white; border:1px solid #d5e1ea; border-radius:8px; }
        QPushButton,QComboBox,QSpinBox,QLineEdit { background:white; padding:6px; border:1px solid #bdcedb; border-radius:5px; }
        QLineEdit#archivePath { background:#eff4f8; color:#52677a; }
        QLineEdit#archiveQuery:focus { border-color:#0a7268; background:#f1fffc; }
        QPushButton:hover { background:#e2eff7; }
        QPushButton#start:enabled { background:#0a7268; color:white; border-color:#0a7268; font-weight:bold; }
        QPushButton#stop:enabled { color:#ad1936; border-color:#ad1936; }
        *:disabled { color:#8596a4; }
        QTabBar::tab { padding:11px 20px; margin-right:4px; }
        QTabBar::tab:selected { background:white; color:#086960; border-bottom:3px solid #0a7268; font-weight:bold; }
        QTableWidget,QListWidget { background:white; alternate-background-color:#f4f8fb; gridline-color:#edf1f5; border:1px solid #d5e1ea; }
        QHeaderView::section { background:#edf4f8; padding:6px; border:none; font-weight:bold; }
        QAbstractItemView::item:selected { color:#12354c; background:#cde6f2; }
    )");
    setObjectName("root");
    auto main = new QVBoxLayout(this);
    main->setContentsMargins(20,15,20,12);
    main->setSpacing(10);
    auto title = new QLabel("B7   /   Log Aggregation Pipeline");
    title->setObjectName("heading");
    state->setObjectName("status");
    start->setObjectName("start");
    stop->setObjectName("stop");
    auto refresh = new QPushButton("Refresh Graphs");
    main->addLayout(row({title,state,refresh,start,pauseRun,resumeRun,stop}));
    auto cards = new QHBoxLayout;
    int index = 0;
    for (auto name : {"Collected","Filtered","Archived","Pending"}) {
        auto card = new QFrame;
        card->setObjectName("card");
        auto layout = new QHBoxLayout(card);
        auto metric = metrics[index++] = new QLabel("—");
        metric->setObjectName("number");
        layout->addWidget(new QLabel(name));
        layout->addWidget(metric,0,Qt::AlignRight);
        cards->addWidget(card);
    }
    main->addLayout(cards);
    auto live = row({groupId,latency});
    live->addStretch();
    main->addLayout(live);
    main->addWidget(tabs,1);
    notice->setTextFormat(Qt::PlainText);
    notice->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    notice->setText("Ready   ·   Source and algorithm settings are locked during a run. Click a graph to enlarge it.");
    main->addWidget(notice);

    const QStringList titles{"Collector","Parser and Filter","Alerting and Storage"};
    QVBoxLayout *left[3], *page[3];
    for (int i=0; i<3; ++i) {
        auto panel = new QWidget;
        tabs->addTab(panel,titles[i]);
        page[i] = new QVBoxLayout(panel);
        page[i]->setContentsMargins(16,12,16,12);
        auto top = new QHBoxLayout;
        page[i]->addLayout(top, i==0 ? 1 : 3);
        left[i] = new QVBoxLayout;
        top->addLayout(left[i], 5);
        auto graph = graphs[i] = new Chart;
        graph->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);
        graph->setCursor(Qt::PointingHandCursor);
        graph->setMinimumSize(350,210);
        top->addWidget(graph,7);
        processes[i] = new QLabel("Parent and worker offline");
        queues[i] = new QLabel("Queue  —");
        left[i]->addLayout(row({processes[i],queues[i]}));
        policies[i] = new QComboBox;
    }
    graphs[3] = new Chart;
    graphs[3]->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);
    graphs[3]->setCursor(Qt::PointingHandCursor);
    tabs->addTab(graphs[3],"Pause experiment");
    policies[0]->addItem("First Come First Served","fcfs");
    policies[0]->addItem("Round Robin","rr");
    policies[1]->addItem("FIFO compatibility","fifo");
    policies[1]->addItem("Shortest Job First","sjf");
    policies[1]->addItem("Non-Preemptive Priority","priority");
    policies[2]->addItem("FIFO","fifo");
    policies[2]->addItem("LRU","lru");
    quantum->setRange(1,INT_MAX);
    quantum->setValue(2);
    capacity->setRange(1,INT_MAX);
    capacity->setValue(64);
    left[0]->addSpacing(16);
    left[0]->addLayout(row({policies[0],new QLabel("Quantum (records)"),quantum}));
    left[0]->addWidget(new QLabel("Log sources   ·   Select two readable files"));
    left[0]->addWidget(sources,1);
    sources->setWordWrap(true);
    sources->setSpacing(5);
    sources->setSelectionMode(QAbstractItemView::ExtendedSelection);
    left[0]->addLayout(row({add,remove}));
    left[0]->addWidget(flow);
    addFiles({"samples/a.log","samples/b.log"});
    connect(add,&QPushButton::clicked,this,[this] {
        addFiles(QFileDialog::getOpenFileNames(this,"Choose log sources","samples"));
    });
    connect(remove,&QPushButton::clicked,this,[this] {
        qDeleteAll(sources->selectedItems());
        labelFiles();
    });
    connect(policies[0],&QComboBox::currentIndexChanged,this,[this]{ controls(); });

    left[1]->addLayout(row({new QLabel("Processing order"),policies[1]}));
    left[1]->addWidget(new QLabel("Forward these severities   ·   Independent of order"));
    auto filters = new QHBoxLayout;
    for (auto text : levels) {
        auto check = new QCheckBox(text);
        check->setChecked(true);
        checks << check;
        filters->addWidget(check);
    }
    left[1]->addLayout(filters);
    left[1]->addLayout(row({apply,reloadStatus}));
    left[1]->addWidget(parserCounts);
    left[1]->addStretch();
    page[1]->addWidget(new QLabel("Parser output   ·   Sampled before filtering   /   Latest 200 previews"));
    page[1]->addWidget(parsed=table(),3);
    left[2]->addLayout(row({new QLabel("Cache"),policies[2],new QLabel("Capacity"),capacity}));
    cache->setText("Cache statistics unavailable");
    left[2]->addWidget(cache);
    left[2]->addLayout(row({flush,flushStatus}));
    archive->setObjectName("archivePath");
    archive->setReadOnly(true);
    left[2]->addWidget(new QLabel("Archive path (read-only)"));
    archive->setPlaceholderText("Archive path appears when the pipeline starts");
    left[2]->addWidget(archive);
    left[2]->addStretch();
    auto history = new QTabWidget;
    history->addTab(alerts=table(),"CRITICAL alerts   ·   Sampled");
    auto results = new QWidget;
    history->addTab(results,"Archive search");
    auto layout = new QVBoxLayout(results);
    query->setObjectName("archiveQuery");
    query->setPlaceholderText("Record ID or message");
    // Both the outer Storage tab and the inner search tab can reveal the input.
    auto focusSearch = [this] {
        if (query->isVisible()) query->setFocus(Qt::TabFocusReason);
    };
    connect(history,&QTabWidget::currentChanged,this,focusSearch);
    connect(tabs,&QTabWidget::currentChanged,this,focusSearch);
    severity->addItem("All severities");
    severity->addItems(levels);
    layout->addLayout(row({query,severity,search,found}));
    layout->addWidget(matches=table());
    page[2]->addWidget(history,3);
    connect(search,&QPushButton::clicked,this,&Dashboard::searchArchive);
    connect(query,&QLineEdit::returnPressed,this,&Dashboard::searchArchive);
    connect(&watcher,&QFutureWatcher<Results>::finished,this,[this] {
        auto result = watcher.result();
        matches->setRowCount(0);
        append(matches,result.rows);
        found->setText(result.summary);
        controls();
    });
    connect(refresh,&QPushButton::clicked,this,&Dashboard::graphsRefresh);
    connect(start,&QPushButton::clicked,this,&Dashboard::launch);
    connect(pauseRun,&QPushButton::clicked,this,[this] {
        if (process.write("P",1)==1) state->setText("Pausing");
        controls();
    });
    connect(resumeRun,&QPushButton::clicked,this,[this] {
        if (process.write("C",1)==1) state->setText("Resuming");
        controls();
    });
    connect(stop,&QPushButton::clicked,this,&Dashboard::requestStop);
    connect(apply,&QPushButton::clicked,this,[this]{ if (saveFilter()) signalRequest('R'); });
    connect(flush,&QPushButton::clicked,this,[this]{ signalRequest('F'); });
    connect(&process,&QProcess::started,this,[this] {
        state->setText("Running");
        if (stopping) requestStop();
    });
    connect(&process,&QProcess::readyReadStandardOutput,this,[this]{ readOutput(false); });
    connect(&process,&QProcess::readyReadStandardError,this,[this]{ readOutput(true); });
    connect(&process,&QProcess::finished,this,[this](int code,QProcess::ExitStatus status){
        finish(code==0 && status==QProcess::NormalExit);
    });
    connect(&process,&QProcess::errorOccurred,this,[this](QProcess::ProcessError error){
        notice->setText(process.errorString());
        if (error==QProcess::FailedToStart) finish(false);
    });
    auto timer = new QTimer(this);
    connect(timer,&QTimer::timeout,this,&Dashboard::renderRows);
    timer->start(100);
    graphsRefresh();
    controls();
}

void Dashboard::labelFiles()
{
    for (int i=0; i<sources->count(); ++i) {
        auto item = sources->item(i);
        auto path = item->data(Qt::UserRole).toString();
        item->setText(QString(i ? "B    " : "A    ") + QFileInfo(path).fileName() + "\n" + path);
        item->setToolTip(item->text());
    }
    controls();
}

void Dashboard::addFiles(const QStringList& paths)
{
    if (paths.size()+sources->count()>2) {
        notice->setText("The pipeline supports two sources. Remove a file before adding another.");
        return;
    }
    for (const auto& path : paths) {
        QFileInfo file(path);
        if (!file.isFile() || !file.isReadable()) {
            notice->setText("Cannot read " + path);
            continue;
        }
        auto item = new QListWidgetItem(sources);
        item->setData(Qt::UserRole,file.absoluteFilePath());
    }
    labelFiles();
}

void Dashboard::searchArchive()
{
    if (!search->isEnabled()) return;
    search->setEnabled(false);
    start->setEnabled(false);
    found->setText("Searching…");
    auto path = archive->text(), text = query->text();
    auto level = severity->currentIndex() ? severity->currentText() : QString();
    watcher.setFuture(QtConcurrent::run([path,text,level] {
        Results result;
        QFile file(path);
        if (!file.open(QFile::ReadOnly)) return Results{{},file.errorString()};
        qint64 count=0, end=file.size();
        while (file.pos()<end) {
            auto line=file.readLine(4098);
            if (!line.endsWith('\n')) break;
            line.chop(1);
            try {
                auto fields=decode(line.toStdString(),4);
                QStringList row;
                for (auto& field : fields) row << QString::fromStdString(field);
                if (!level.isEmpty() && row[2]!=level) continue;
                if (!row[0].contains(text,Qt::CaseInsensitive) && !row[3].contains(text,Qt::CaseInsensitive)) continue;
                if (++count<=200) result.rows << row;
            } catch (const std::exception&) { return Results{{},"Invalid archive record"}; }
        }
        result.summary=QString("%1 matches · first 200").arg(count);
        return result;
    }));
}
