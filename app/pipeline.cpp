#include "dashboard.h"
#include "../common/ipc.h"
#include <QCloseEvent>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QDir>
#include <csignal>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>

void Dashboard::controls()
{
    start->setEnabled(!active && !watcher.isRunning());
    bool running=active && !stopping && state->text()=="Running";
    bool allLive=ready;
    for (auto label: processes) allLive &= label->property("live").toBool();
    pauseRun->setEnabled(running && allLive);
    resumeRun->setEnabled(active && !stopping && state->text()=="Paused");
    for (auto box: checks) box->setEnabled(!active || running);
    stop->setEnabled(active && !stopping);
    for (auto box : policies) box->setEnabled(!active);
    capacity->setEnabled(!active);
    quantum->setEnabled(!active && policies[0]->currentIndex()==1);
    add->setEnabled(!active && sources->count()<2);
    remove->setEnabled(!active && sources->count()>0);
    search->setEnabled(!archive->text().isEmpty() && !watcher.isRunning());
    apply->setEnabled(running && processes[1]->property("live").toBool() &&
                      reloadStatus->text()!="Requested");
    flush->setEnabled(running && processes[2]->property("live").toBool() &&
                      flushStatus->text()!="Requested");
}

bool Dashboard::saveFilter()
{
    QStringList selected;
    for (auto box : checks) if (box->isChecked()) selected << box->text();
    if (selected.empty()) {
        reloadStatus->setText("Select at least one severity");
        notice->setText("Empty filter rejected. Previous settings retained.");
        return false;
    }
    QSaveFile file(directory+"/severity.conf");
    auto bytes = selected.join(' ').toUtf8()+'\n';
    if (!file.open(QFile::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit()) {
        notice->setText(file.errorString());
        reloadStatus->setText("Save failed");
        return false;
    }
    return true;
}

void Dashboard::launch()
{
    if (active || watcher.isRunning()) return;
    auto env = QProcessEnvironment::systemEnvironment();
    for (int i=0; i<2; ++i) {
        auto item = sources->item(i);
        QFileInfo file(item ? item->data(Qt::UserRole).toString() : QString());
        if (!file.isFile() || !file.isReadable()) {
            notice->setText("Select two readable source files.");
            return;
        }
        env.insert(i ? "B7_SOURCE_B" : "B7_SOURCE_A",file.absoluteFilePath());
    }
    if (QFileInfo("logs").isSymLink() || !QFileInfo("logs").isDir()) {
        notice->setText("Missing or unsafe logs directory.");
        return;
    }
    QTemporaryDir run("logs/run.XXXXXX");
    if (!run.isValid()) { notice->setText(run.errorString()); return; }
    directory = QFileInfo(run.path()).absoluteFilePath();
    if (!saveFilter()) return;
    // Linux O_RDWR keeps the read end open between module connections.
    auto path = QFile::encodeName(directory+"/dashboard.pipe");
    if (mkfifo(path.constData(),0600)<0 ||
        (previewFd=::open(path.constData(),O_RDWR|O_NONBLOCK|O_CLOEXEC|O_NOFOLLOW))<0) {
        notice->setText("Cannot open telemetry FIFO. "+QString::fromLocal8Bit(strerror(errno)));
        return;
    }
    incoming.clear();
    run.setAutoRemove(false);
    notifier = new QSocketNotifier(previewFd,QSocketNotifier::Read,this);
    connect(notifier,&QSocketNotifier::activated,this,&Dashboard::receive);
    archive->setText(directory+"/archive.log");
    archive->setCursorPosition(archive->text().size());
    archive->setToolTip(archive->text());
    env.insert("B7_FILTER",directory+"/severity.conf");
    env.insert("B7_ARCHIVE",archive->text());
    env.insert("B7_DASHBOARD","1");
    env.insert("B7_QUANTUM",QString::number(quantum->value()));
    env.insert("B7_CAPACITY",QString::number(capacity->value()));
    const QStringList keys{"B7_COLLECTOR","B7_PARSER","B7_CACHE"};
    for (int i=0; i<3; ++i) {
        env.insert(keys[i],policies[i]->currentData().toString());
        processes[i]->setText("Starting…");
        processes[i]->setProperty("live",false);
        queues[i]->setText("Queue  —");
        queueFinal[i]=false;
    }
    for (auto table : {parsed,alerts,matches}) table->setRowCount(0);
    for (auto label : {flow,parserCounts,cache,found,reloadStatus,flushStatus}) label->clear();
    ready=stopping=filterFinal=cacheFinal=false;
    active=true;
    parsedCount=collected=filtered=stored=0;
    output.clear();
    errors.clear();
    notice->setToolTip({});
    updateCounts();
    groupId->setText("PGID —");
    latency->setText("Last pause —");
    state->setText("Starting");
    notice->setText("Source and algorithm settings are locked until this run finishes.");
    controls();
    process.setWorkingDirectory(directory);
    process.setProcessEnvironment(env);
    auto bin=QDir::current().absoluteFilePath("build");
    process.start(bin+"/launcher",{bin});
}

void Dashboard::signalRequest(char command)
{
    auto label=command=='R' ? reloadStatus : flushStatus;
    label->setText(process.write(&command,1)==1 ? "Requested" : "Request failed");
    controls();
}

void Dashboard::requestStop()
{
    if (!active) return;
    stopping=true;
    state->setText("Stopping");
    controls();
    // The launcher installs SIGINT before announcing readiness, then owns
    // the four-second drain deadline and reaps every descendant.
    if (ready && process.processId()>1) ::kill(process.processId(),SIGINT);
}

void Dashboard::closeEvent(QCloseEvent *event)
{
    if (!active) return;
    closing=true;
    event->ignore();
    requestStop();
}

void Dashboard::finish(bool ok)
{
    readOutput(false);
    readOutput(true);
    receive();
    renderRows();
    delete notifier;
    notifier=nullptr;
    ::close(previewFd);
    previewFd=-1;
    QFile::remove(directory+"/dashboard.pipe");
    active=false;
    for (auto label : processes) {
        label->setProperty("live",false);
        label->setText(label->text().section(" · ",0,0)+" · exited");
    }
    for (auto label : {reloadStatus,flushStatus})
        if (label->text()=="Requested") label->setText("No acknowledgement");
    state->setText(ok ? (stopping ? "Stopped" : "Completed") : "Error");
    if (ok) notice->setText("Run complete   ·   Source and algorithm settings unlocked. Archive available in Alerting and Storage.");
    else metrics[3]->setText("Unconfirmed");
    controls();
    // Stop disables the focused button. Restore typing if search was already open.
    if (ok && !closing && query->isVisible() && !severity->hasFocus() &&
        !matches->hasFocus() && !archive->hasFocus())
        query->setFocus(Qt::OtherFocusReason);
    if (closing) QTimer::singleShot(0,this,&QWidget::close);
}

void Dashboard::updateCounts()
{
    parserCounts->setText(QString("Parsed   %1      Filtered   %2").arg(parsedCount).arg(filtered));
    metrics[0]->setText(QString::number(collected));
    metrics[1]->setText(QString::number(filtered));
    metrics[2]->setText(QString::number(stored));
    metrics[3]->setText(QString::number(qMax<qint64>(0,collected-filtered-stored)));
}

// QProcess may split a line at any byte. Keep incomplete lines for the next callback.
void Dashboard::readOutput(bool error)
{
    auto& buffer=error ? errors : output;
    buffer += error ? process.readAllStandardError() : process.readAllStandardOutput();
    int end;
    while ((end=buffer.indexOf('\n'))>=0) {
        auto line=buffer.left(end);
        buffer.remove(0,end+1);
        if (error) {
            notice->setText(QString::fromUtf8(line));
            notice->setToolTip((notice->toolTip()+"\n"+notice->text()).right(4096));
            if (line.startsWith("Parser reload failed")) {
                reloadStatus->setText("Failed · previous filter retained");
                controls();
            }
        } else message(line,true);
    }
    if (buffer.size()>8192) buffer.clear();
}

void Dashboard::receive()
{
    char data[8192];
    for (int i=0; i<16; ++i) {
        auto n=::read(previewFd,data,sizeof data);
        if (n<=0) break;
        incoming.append(data,n);
        int end;
        while ((end=incoming.indexOf('\n'))>=0) {
            message(incoming.left(end),false);
            incoming.remove(0,end+1);
        }
        if (incoming.size()>4096) incoming.clear();
    }
}

void Dashboard::message(const QByteArray& bytes, bool reliable)
{
    if (bytes.startsWith("parsed ") || bytes.startsWith("alert ")) {
        try {
            auto fields=decode(bytes.mid(bytes.indexOf(' ')+1).toStdString(),4);
            QStringList row;
            for (const auto& field : fields) row << QString::fromStdString(field);
            auto& rows=bytes.startsWith("parsed ") ? previews : warnings;
            if (rows.size()==200) rows.removeFirst();
            rows << row;
        } catch (const std::exception&) { notice->setText("Malformed preview"); }
        return;
    }
    auto line=QString::fromUtf8(bytes);
    auto parts=line.split(' ');
    int module=names.indexOf(parts[0]);
    if (parts[0]=="group" && parts.size()==2) {
        groupId->setText("PGID "+parts[1]);
    } else if (parts[0]=="paused" && parts.size()==6 && !stopping) {
        receive(); // Drain older samples before installing the stopped snapshots.
        renderRows();
        state->setText("Paused");
        latency->setText("Last live pause   "+parts[2]+" ms");
        for (int i=0; i<3; ++i) {
            processes[i]->setText(processes[i]->text().section(" · ",0,0)+" · stopped");
            queues[i]->setText("Paused snapshot  "+parts[3+i]+" / 32");
        }
        controls();
    } else if ((parts[0]=="resumed" || line=="pause unavailable") && !stopping) {
        if (line=="pause unavailable") notice->setText("Pause unavailable. Check worker status.");
        state->setText("Running");
        for (int i=0;i<3;++i) {
            if (processes[i]->property("live").toBool())
                processes[i]->setText(processes[i]->text().section(" · ",0,0)+" · running");
            if (queues[i]->text().startsWith("Paused")) queues[i]->setText("Queue  —");
        }
        controls();
    } else if (line=="ready") {
        ready=true;
        controls();
        if (stopping) requestStop();
    } else if (module>=0 && parts.size()==7 && parts[1]=="parent") {
        processes[module]->setText("PID "+parts[3].chopped(1)+"   Worker "+parts[6]+" · running");
        processes[module]->setProperty("live",true);
        controls();
    } else if (module>=0 && line.contains("worker exited")) {
        processes[module]->setText(processes[module]->text().section(" · ",0,0)+" · worker exited");
        processes[module]->setProperty("live",false);
        controls();
    } else if (parts[0]=="queue" && parts.size()==6) {
        int i=names.indexOf(parts[1]);
        if (i<0 || queueFinal[i]) return;
        queueFinal[i]=reliable;
        queues[i]->setText("Queue  "+parts[2]+" / "+parts[3]);
        if (i==0) {
            collected=parts[4].toLongLong();
            flow->setText("Collected   "+parts[4]+"      Forwarded   "+parts[5]);
        }
        if (i==1) parsedCount=parts[4].toLongLong();
    } else if (parts[0]=="filtered" && parts.size()==2 && !filterFinal) {
        filtered=parts[1].toLongLong();
        filterFinal=reliable;

    } else if (parts[0]=="cache" && parts.size()==6 && !cacheFinal) {
        cacheFinal=reliable;
        stored=parts[1].toLongLong();
        double hits=parts[3].toDouble(), total=hits+parts[4].toDouble();
        cache->setText(QString("Stored %1     Cache size %2     Evictions %3\nHits %4     Misses %5     Hit rate %6%")
            .arg(parts[1],parts[2],parts[5],parts[3],parts[4],QString::number(total ? 100*hits/total : 0,'f',2)));
    } else if (line=="Parser filter reloaded") {
        reloadStatus->setText("Reloaded");
        controls();
    } else if (line.startsWith("flush ")) {
        flushStatus->setText(parts.value(1)=="ok" ? "Flushed "+parts.value(2)+" records" : "Flush failed");
        controls();
    } else if (line.startsWith("request failed")) {
        (line.endsWith('R') ? reloadStatus : flushStatus)->setText("Request failed");
        controls();
    }
    updateCounts();
}
