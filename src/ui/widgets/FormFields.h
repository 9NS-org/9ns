#pragma once

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLineEdit>

#include "ui/widgets/HelpButton.h"

namespace FormFields {

inline QHBoxLayout* withHelp(QWidget* field, HelpButton* help) {
    auto* row = new QHBoxLayout;
    row->addWidget(field, 1);
    row->addWidget(help);
    return row;
}

template <typename Dialog>
QDialogButtonBox* saveCancelButtons(Dialog* dialog, void (Dialog::*save)()) {
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, dialog);
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, save);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    return buttons;
}

inline QLineEdit* technicalInput(QWidget* parent, const QString& name,
                                 QLineEdit::EchoMode mode = QLineEdit::Normal) {
    auto* edit = new QLineEdit(parent);
    edit->setObjectName(name);
    edit->setLayoutDirection(Qt::LeftToRight);
    edit->setEchoMode(mode);
    return edit;
}

inline void selectData(QComboBox* combo, const QString& value, const QString& missingLabel = {}) {
    int index = combo->findData(value);
    if (index < 0) {
        if (missingLabel.isEmpty()) return;
        combo->addItem(missingLabel, value);
        index = combo->count() - 1;
    }
    combo->setCurrentIndex(index);
}

}
