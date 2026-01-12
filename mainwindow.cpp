#include "mainwindow.h"
#include "./ui_mainwindow.h"

#include "ethercatwidget.h"

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    EthercatWidget* widget = new EthercatWidget(this);
    setCentralWidget(widget);
}

MainWindow::~MainWindow()
{
    delete ui;
}
