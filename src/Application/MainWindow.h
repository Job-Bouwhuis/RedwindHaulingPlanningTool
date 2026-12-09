#pragma once

#include <QMainWindow>

namespace pyro::core { class WorldDataService; }

class MainWindow final : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

private:
    pyro::core::WorldDataService *worldDataService_ = nullptr;
};
