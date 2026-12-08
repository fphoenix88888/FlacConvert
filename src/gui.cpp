#include "conversion.h"

#include <KMessageWidget>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMetaObject>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>
#include <QtAlgorithms>

namespace {
void showMetadata(QWidget *parent, const QString &file, const QJsonObject &data)
{
    QDialog dialog(parent);
    dialog.setWindowTitle("Metadata — " + QFileInfo(file).fileName());
    dialog.resize(760, 520);
    auto *layout = new QVBoxLayout(&dialog);
    auto *view = new QPlainTextEdit(QString::fromUtf8(QJsonDocument(data).toJson()));
    view->setReadOnly(true);
    layout->addWidget(view, 1);
    auto *save = new QPushButton("匯出 JSON…");
    layout->addWidget(save);
    QObject::connect(save, &QPushButton::clicked, &dialog, [&] {
        const auto path = QFileDialog::getSaveFileName(&dialog, "匯出 metadata",
                                                     QFileInfo(file).fileName() + ".json", "JSON (*.json)");
        if (path.isEmpty())
            return;
        if (QFileInfo(path).canonicalFilePath() == QFileInfo(file).canonicalFilePath()) {
            QMessageBox::warning(&dialog, "無法匯出", "請為 JSON 選擇其他路徑");
            return;
        }
        const auto error = exportMetadata(path, data);
        if (!error.isEmpty())
            QMessageBox::warning(&dialog, "無法匯出", error);
    });
    dialog.exec();
}

void editProfiles(QWidget *parent, const Profile &selected)
{
    QDialog dialog(parent);
    dialog.setWindowTitle("設定檔管理");
    auto *layout = new QFormLayout(&dialog);
    QLineEdit name(selected.name);
    QSpinBox rate, compression;
    QComboBox bits;
    rate.setRange(0, 655350);
    rate.setSpecialValueText("來源");
    rate.setValue(selected.sampleRate);
    bits.addItem("來源／自動", 0);
    bits.addItem("16-bit", 16);
    bits.addItem("24-bit", 24);
    bits.setCurrentIndex(bits.findData(selected.bits));
    compression.setRange(0, 12);
    compression.setValue(selected.compression);
    layout->addRow("設定檔名稱", &name);
    layout->addRow("取樣率 (Hz)", &rate);
    layout->addRow("位元深度", &bits);
    layout->addRow("壓縮等級", &compression);
    QDialogButtonBox buttons(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    auto *remove = buttons.addButton("刪除自訂設定檔", QDialogButtonBox::DestructiveRole);
    layout->addRow(&buttons);
    const auto update = [&](bool deleting) {
        if (deleting && QMessageBox::question(&dialog, "刪除設定檔", "要刪除此自訂設定檔嗎？")
                != QMessageBox::Yes)
            return;
        QString error;
        if (setProfile({name.text().trimmed(), rate.value(), bits.currentData().toInt(),
                        compression.value()}, deleting, error))
            dialog.accept();
        else
            QMessageBox::warning(&dialog, "無法更新設定檔", error);
    };
    QObject::connect(&buttons, &QDialogButtonBox::accepted, &dialog, [&] { update(false); });
    QObject::connect(remove, &QPushButton::clicked, &dialog, [&] { update(true); });
    QObject::connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    dialog.exec();
}
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    initialize();
    QWidget window;
    window.setWindowTitle("FlacConvert");
    window.resize(760, 560);
    auto *layout = new QVBoxLayout(&window);
    auto *banner = new KMessageWidget;
    banner->setWordWrap(true);
    banner->hide();
    layout->addWidget(banner);
    auto *files = new QListWidget;
    files->setSelectionMode(QAbstractItemView::ExtendedSelection);
    layout->addWidget(files, 1);
    auto *row = new QHBoxLayout;
    auto *add = new QPushButton("加入檔案…");
    auto *remove = new QPushButton("移除");
    auto *inspectFile = new QPushButton("查閱 metadata");
    for (auto *button : {add, remove, inspectFile})
        row->addWidget(button);
    row->addStretch();
    layout->addLayout(row);

    auto *form = new QFormLayout;
    auto *profileRow = new QHBoxLayout;
    auto *profile = new QComboBox;
    auto *manage = new QPushButton("管理設定檔…");
    profileRow->addWidget(profile, 1);
    profileRow->addWidget(manage);
    form->addRow("轉換設定檔", profileRow);
    auto *summary = new QLabel;
    form->addRow(summary);
    auto *backup = new QCheckBox("轉換前匯出來源 metadata JSON");
    form->addRow(backup);
    layout->addLayout(form);
    auto *start = new QPushButton("轉換成 FLAC");
    layout->addWidget(start);
    auto *log = new QPlainTextEdit;
    log->setReadOnly(true);
    layout->addWidget(log, 1);

    QList<Profile> available;
    const auto reload = [&] {
        const auto selected = profile->currentText();
        available = profiles();
        profile->clear();
        for (const auto &p : available)
            profile->addItem(p.name);
        profile->setCurrentIndex(qMax(0, profile->findText(selected)));
    };
    QObject::connect(profile, &QComboBox::currentIndexChanged, &window, [&](int index) {
        if (index < 0)
            return;
        const auto &p = available.at(index);
        const QString rate = p.sampleRate ? QString("%1 Hz").arg(p.sampleRate) : "來源取樣率";
        const QString depth = p.bits ? QString("%1-bit").arg(p.bits) : "自動位元深度";
        summary->setText(QString("%1 · %2 · 壓縮等級 %3").arg(rate, depth).arg(p.compression));
    });
    reload();
    QObject::connect(add, &QPushButton::clicked, &window, [&] {
        for (const auto &file : QFileDialog::getOpenFileNames(&window, "選擇來源音訊")) {
            if (files->findItems(file, Qt::MatchExactly).isEmpty())
                files->addItem(file);
        }
    });
    QObject::connect(remove, &QPushButton::clicked, &window, [&] {
        qDeleteAll(files->selectedItems());
    });
    QObject::connect(manage, &QPushButton::clicked, &window, [&] {
        editProfiles(&window, available.at(profile->currentIndex()));
        reload();
    });
    QObject::connect(inspectFile, &QPushButton::clicked, &window, [&] {
        if (!files->currentItem())
            return;
        const auto file = files->currentItem()->text();
        QString error;
        const auto metadata = inspect(file, error);
        if (error.isEmpty())
            showMetadata(&window, file, metadata);
        else
            QMessageBox::warning(&window, "無法讀取 metadata", error);
    });

    QFutureWatcher<QList<Result>> worker;
    QObject::connect(start, &QPushButton::clicked, &window, [&] {
        QStringList inputs;
        for (int index = 0; index < files->count(); ++index)
            inputs << files->item(index)->text();
        if (inputs.isEmpty())
            return;
        const auto selected = available.at(profile->currentIndex());
        const bool json = backup->isChecked();
        start->setEnabled(false);
        banner->setText("正在轉換音訊…");
        banner->setMessageType(KMessageWidget::Information);
        banner->show();
        // Keep the dispatcher alive while the worker requests conflict decisions.
        app.setQuitOnLastWindowClosed(false);
        worker.setFuture(QtConcurrent::run([inputs, selected, json, &window] {
            QList<Result> results;
            for (const auto &file : inputs) {
                results << convert(file, selected, json, [&](const QString &path) {
                    Conflict answer = Conflict::Skip;
                    QMetaObject::invokeMethod(&window, [&] {
                        if (!window.isVisible())
                            return;
                        QMessageBox prompt(QMessageBox::Question, "同名檔案",
                                           path + "\n這個輸出路徑已存在。", QMessageBox::NoButton, &window);
                        auto *rename = prompt.addButton("另存新檔", QMessageBox::AcceptRole);
                        auto *overwrite = prompt.addButton("覆寫", QMessageBox::DestructiveRole);
                        auto *skip = prompt.addButton("跳過", QMessageBox::RejectRole);
                        prompt.setDefaultButton(skip);
                        prompt.exec();
                        if (prompt.clickedButton() == rename)
                            answer = Conflict::Rename;
                        if (prompt.clickedButton() == overwrite)
                            answer = Conflict::Overwrite;
                    }, Qt::BlockingQueuedConnection);
                    return answer;
                });
            }
            return results;
        }));
    });
    QObject::connect(&worker, &QFutureWatcherBase::finished, &window, [&] {
        const auto results = worker.result();
        int warnings = 0;
        int failures = 0;
        for (const auto &result : results) {
            if (!result.backup.isEmpty())
                log->appendPlainText(result.backup);
            if (!result.output.isEmpty())
                log->appendPlainText(result.output);
            if (result.skipped)
                log->appendPlainText("已跳過同名檔案");
            if (!result.error.isEmpty()) {
                log->appendPlainText(result.error);
                ++failures;
            }
            if (!result.metadataIssues.isEmpty()) {
                log->appendPlainText("未完整保留的欄位\n" + result.metadataIssues.join('\n'));
                ++warnings;
            }
        }
        banner->setText(QString("批次處理完成。%1 個檔案轉換失敗，%2 個檔案有 metadata 差異。")
                        .arg(failures).arg(warnings));
        banner->setMessageType(failures || warnings ? KMessageWidget::Warning : KMessageWidget::Positive);
        start->setEnabled(true);
        app.setQuitOnLastWindowClosed(true);
        if (!window.isVisible())
            app.quit();
    });
    window.show();
    return app.exec();
}
