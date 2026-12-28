#pragma once
#include "ui/personal/Remote.h"
#include <QFutureWatcher>
#include <QWidget>
class QTableWidget;
class QLabel;
class QMenu;
class QPushButton;
class QProgressBar;
namespace personal {
class PersonalPage : public QWidget {
    Q_OBJECT
public:
    explicit PersonalPage(QWidget* parent);
    ~PersonalPage() override;
    void createServer();
signals:
    void addResolver(QString name, quint16 port);
private:
    struct Profile {
        Target target;
        QString name, status, version, checked, created;
        QStringList history;
        quint16 localPort = 0;
        QFutureWatcher<Result>* worker = nullptr;
        bool tunnel = false;
    };
    QList<Profile> profiles;
    QTableWidget* table;
    QLabel* detail;
    QProgressBar* progress;
    QPushButton *check, *deploy, *use, *manage;
    int selected() const;
    int find(const QString& id) const;
    void refresh();
    void save();
    void record(Profile& profile, const QString& text);
    void start(Action action, QJsonObject patch = {});
    void submit(Request request);
    void settings(const QJsonObject& values);
    void forget();
    void populateMenu(QMenu& menu, bool includeQuickActions);
    void toggleTunnel();
    void editDomain();
    void addConnectedResolver();
    void showHistory();
};
}
