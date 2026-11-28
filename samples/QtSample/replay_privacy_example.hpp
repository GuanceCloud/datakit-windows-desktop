#pragma once

#include "guance_qt.hpp"

#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>

inline QGroupBox* createReplayPrivacyExample(QWidget* parent, const QString& maskedValue) {
    auto* group = new QGroupBox(QStringLiteral("Replay privacy"), parent);
    auto* form = new QFormLayout(group);
    auto& sdk = guance::qt::Sdk::instance();
    sdk.setReplayTextPrivacy(group, guance::qt::ReplayTextPrivacy::allow);

    form->addRow(QStringLiteral("Public input"), new QLineEdit(QStringLiteral("Public widget note"), group));

    auto* maskedInput = new QLineEdit(maskedValue, group);
    maskedInput->setObjectName(QStringLiteral("acceptancePrivateInput"));
    sdk.setReplayTextPrivacy(maskedInput, guance::qt::ReplayTextPrivacy::maskAllInputs);
    form->addRow(QStringLiteral("Masked input"), maskedInput);

    auto* hiddenPanel = new QWidget(group);
    auto* panelLayout = new QHBoxLayout(hiddenPanel);
    panelLayout->setContentsMargins(0, 0, 0, 0);
    panelLayout->addWidget(new QLabel(QStringLiteral("synthetic-qt-hidden-child"), hiddenPanel));
    sdk.setReplayHidden(hiddenPanel);
    form->addRow(QStringLiteral("Hidden container"), hiddenPanel);
    return group;
}
