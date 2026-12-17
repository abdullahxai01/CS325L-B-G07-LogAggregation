#include "../gui/dashboard.h"
#include <QTest>
#include <QTemporaryDir>
#include <QDir>
#include <QFile>

class DashboardTest : public QObject {
    Q_OBJECT
    QString root = QDir::currentPath();
    QTemporaryDir temp{root+"/build/ui-XXXXXX"};

    static void write(const QString& path,const QByteArray& data) {
        QFile file(path);
        QVERIFY(file.open(QFile::WriteOnly));
        QCOMPARE(file.write(data),data.size());
    }

private slots:
    void initTestCase() {
        QVERIFY(temp.isValid());
        QVERIFY(QDir::setCurrent(temp.path()));
        QVERIFY(QDir().mkdir("logs"));
        for (auto dir : {"build","samples","experiments"})
            QVERIFY(QFile::link(root+"/"+dir,dir));
        qInfo() << "Display" << QGuiApplication::platformName();
    }

    void cleanupTestCase() { QVERIFY(QDir::setCurrent(root)); }

    void pipeline() {
        Dashboard w;
        w.show();
        QCOMPARE(w.tabs->count(),3);
        for (auto graph : w.graphs) {
            QVERIFY(!graph->pixmap().isNull());
            QVERIFY(graph->toolTip().contains(','));
        }
        QCOMPARE(w.sources->count(),2);
        w.start->click();
        QTRY_VERIFY(!w.active);
        QVERIFY2(w.state->text()=="Stopped",qPrintable(w.notice->text()));
        QCOMPARE(w.stored,4);
        QCOMPARE(w.parsed->rowCount(),4);
        w.sources->selectAll();
        w.remove->click();
        w.addFiles({"missing"});
        w.start->click();
        QVERIFY(!w.active);
        QCOMPARE(w.sources->count(),0);
        write("alpha.log","INFO evicted | data\\x\nWARN filtered out\n");
        write("beta.log","CRITICAL overheating\nERROR disk failure\n");
        w.addFiles({"alpha.log","beta.log"});
        w.quantum->setValue(0);
        w.capacity->setValue(-1);
        QCOMPARE(w.quantum->value(),1);
        QCOMPARE(w.capacity->value(),1);
        for (auto box : w.checks) box->setChecked(false);
        w.start->click();
        QVERIFY(!w.active);
        for (auto box : w.checks) box->setChecked(box->text()!="WARN");
        w.policies[0]->setCurrentIndex(1);
        w.policies[1]->setCurrentIndex(2);
        w.policies[2]->setCurrentIndex(1);
        w.start->click();
        QVERIFY(w.active);
        QVERIFY(!w.start->isEnabled());
        auto run=w.directory;
        w.launch();
        QCOMPARE(w.directory,run);
        auto env=w.process.processEnvironment();
        QCOMPARE(env.value("B7_COLLECTOR"),"rr");
        QCOMPARE(env.value("B7_PARSER"),"priority");
        QCOMPARE(env.value("B7_CACHE"),"lru");
        QTRY_VERIFY(!w.active);
        QCOMPARE(w.state->text(),"Stopped");
        QCOMPARE(w.collected,4);
        QCOMPARE(w.filtered,1);
        QCOMPARE(w.stored,3);
        QCOMPARE(w.parsed->rowCount(),4);
        QCOMPARE(w.parsed->findItems("filtered out",Qt::MatchContains).size(),1);
        QCOMPARE(w.alerts->rowCount(),1);
        QCOMPARE(w.alerts->item(0,2)->text(),"CRITICAL");
        QVERIFY(w.cache->text().contains("Evictions 2"));
        // Priority processes CRITICAL first. Its entry was evicted by the later records.
        w.query->setText("B-2");
        w.severity->setCurrentText("CRITICAL");
        w.search->click();
        QTRY_COMPARE(w.matches->rowCount(),1);
        QCOMPARE(w.matches->item(0,3)->text(),"CRITICAL overheating");
        w.query->setText("data\\x");
        w.severity->setCurrentIndex(0);
        w.search->click();
        QTRY_COMPARE(w.matches->item(0,0)->text(),"A-1");
        qInfo() << "Parser rows" << w.parsed->rowCount() << "archived" << w.stored
                << "evicted ID found and escaped message matched" << w.cache->text();
        if (qEnvironmentVariableIsSet("B7_CAPTURE") && QGuiApplication::platformName()=="xcb") {
            for (int i=0; i<3; ++i) {
                w.tabs->setCurrentIndex(i);
                QTest::qWait(200);
                QVERIFY(w.grab().save(root+"/build/"+w.names[i]+".png"));
            }
        }
    }

    void shutdown() {
        QByteArray data;
        for (int i=0; i<500000; ++i) data+="INFO item "+QByteArray::number(i)+"\n";
        write("big",data);
        write("empty","");
        Dashboard w;
        w.show();
        w.sources->clear();
        w.addFiles({"big","empty"});
        w.policies[1]->setCurrentIndex(1);
        int beats=0;
        QTimer heartbeat;
        connect(&heartbeat,&QTimer::timeout,&w,[&]{ ++beats; });
        heartbeat.start(10);
        for (int pass=0; pass<2; ++pass) {
            w.checks[0]->setChecked(true);
            w.start->click();
            QTRY_VERIFY(w.apply->isEnabled() && w.flush->isEnabled() && w.stored>0);
            QStringList pids;
            for (int i=0; i<3; ++i) {
                QVERIFY(w.queues[i]->text().contains("/ 32"));
                qInfo() << w.names[i] << w.processes[i]->text() << w.queues[i]->text();
                auto words=w.processes[i]->text().simplified().split(' ');
                pids << words.at(1) << words.at(3);
            }
            if (!pass) {
                int before=beats;
                w.flush->click();
                QTRY_VERIFY(w.flushStatus->text().startsWith("Flushed"));
                w.checks[0]->setChecked(false);
                w.apply->click();
                QTRY_COMPARE(w.reloadStatus->text(),"Reloaded");
                QTRY_VERIFY(w.filtered>0);
                auto old=w.filtered;
                write(w.directory+"/severity.conf","INVALID\n");
                w.signalRequest('R');
                QTRY_VERIFY(w.reloadStatus->text().startsWith("Failed"));
                QTRY_VERIFY(w.filtered>old && beats-before>=10);
                qInfo() << "SIGUSR2" << w.flushStatus->text() << "SIGUSR1 reload and rollback, timer ticks" << beats-before;
                w.stop->click();
            } else w.close();
            QTRY_VERIFY_WITH_TIMEOUT(!w.active,8000);
            QCOMPARE(w.state->text(),"Stopped");
            QCOMPARE(w.stored+w.filtered,w.collected);
            QVERIFY(w.collected<500000);
            QFile archive(w.archive->text());
            QVERIFY(archive.open(QFile::ReadOnly));
            QCOMPARE(archive.readAll().count('\n'),w.stored);
            for (auto pid : pids) QVERIFY(!QFileInfo::exists("/proc/"+pid));
            for (auto file : {"raw_logs","parsed_logs","pipeline_status","dashboard.pipe"})
                QVERIFY(!QFileInfo::exists(w.directory+"/"+file));
            qInfo() << (pass?"Close":"Stop") << w.collected << w.filtered << w.stored << "pending" << w.metrics[3]->text();
        }
        QTRY_VERIFY(!w.isVisible());
    }
};

QTEST_MAIN(DashboardTest)
#include "dashboard_test.moc"
