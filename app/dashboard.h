#pragma once
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFutureWatcher>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QProcess>
#include <QPushButton>
#include <QSocketNotifier>
#include <QSpinBox>
#include <QTableWidget>
#include <QTabWidget>
#include <QTimer>

struct Results {
    QList<QStringList> rows;
    QString summary;
};

class Dashboard : public QWidget {
public:
    Dashboard();
private:
    friend class DashboardTest;
    QTabWidget *tabs = new QTabWidget;
    QPushButton *start = new QPushButton("Start Pipeline"), *stop = new QPushButton("Stop Pipeline");
    QPushButton *pauseRun = new QPushButton("Pause"), *resumeRun = new QPushButton("Resume");
    QLabel *groupId = new QLabel("PGID —"), *latency = new QLabel("Last pause —");
    QLabel *state = new QLabel("Stopped"), *notice = new QLabel;
    QStringList names{"Collector","Parser","Storage"};
    QLabel *metrics[4], *queues[3], *processes[3], *graphs[4];
    QComboBox *policies[3];
    QSpinBox *quantum = new QSpinBox, *capacity = new QSpinBox;
    QListWidget *sources = new QListWidget;
    QPushButton *add = new QPushButton("Add files"), *remove = new QPushButton("Remove selected");
    QLabel *parserCounts = new QLabel, *flow = new QLabel, *cache = new QLabel;
    QStringList levels{"INFO","WARN","ERROR","CRITICAL","UNKNOWN"};
    QList<QCheckBox*> checks;
    QPushButton *apply = new QPushButton("Apply Filter"), *flush = new QPushButton("Flush Archive");
    QLabel *reloadStatus = new QLabel, *flushStatus = new QLabel;
    QTableWidget *parsed, *alerts, *matches;
    QLineEdit *archive = new QLineEdit, *query = new QLineEdit;
    QComboBox *severity = new QComboBox;
    QPushButton *search = new QPushButton("Search");
    QLabel *found = new QLabel;
    QFutureWatcher<Results> watcher;
    QProcess process;
    QByteArray output, errors, incoming;
    QString directory;
    bool ready = false, active = false, stopping = false, closing = false;
    bool queueFinal[3]{}, cacheFinal = false, filterFinal = false;
    qint64 parsedCount = 0, collected = 0, filtered = 0, stored = 0;
    int previewFd = -1;
    QSocketNotifier *notifier = nullptr;
    QList<QStringList> previews, warnings;
    void addFiles(const QStringList&);
    void labelFiles();
    void graphsRefresh();
    void searchArchive();
    void launch();
    void finish(bool);
    void requestStop();
    void closeEvent(QCloseEvent*) override;
    bool saveFilter();
    void signalRequest(char);
    void readOutput(bool);
    void receive();
    void message(const QByteArray&, bool reliable);
    void renderRows();
    void updateCounts();
    void controls();
};
