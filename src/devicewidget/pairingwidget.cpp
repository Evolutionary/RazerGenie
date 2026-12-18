// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 TheSn0wst0rm <etavenier@gmail.com>

#include "pairingwidget.h"

#include "util.h"

#include <QComboBox>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLayoutItem>
#include <QLineEdit>
#include <QPair>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpacerItem>
#include <QStringList>
#include <QTimer>
#include <QVBoxLayout>
#include <QVector>

namespace {

// Known wireless mouse PIDs compatible with Razer HyperPolling Wireless Dongle,
// Mouse Dock Pro, and Mouse Dock V2 Pro. Users may also enter any custom 16-bit hex PID.
const QVector<QPair<QString, QString>> &compatibleWirelessMice()
{
    static const QVector<QPair<QString, QString>> devices = {
        { QStringLiteral("Razer Basilisk V3 Pro"), QStringLiteral("0x00AB") },
        { QStringLiteral("Razer Basilisk V3 Pro 35K"), QStringLiteral("0x00CD") },
        { QStringLiteral("Razer Basilisk V3 Pro 35K Phantom Green Edition"), QStringLiteral("0x00D7") },
        { QStringLiteral("Razer Cobra HyperSpeed"), QStringLiteral("0x00DB") },
        { QStringLiteral("Razer Cobra Pro"), QStringLiteral("0x00B0") },
        { QStringLiteral("Razer DeathAdder V3 HyperSpeed"), QStringLiteral("0x00C5") },
        { QStringLiteral("Razer DeathAdder V3 Pro"), QStringLiteral("0x00B7") },
        { QStringLiteral("Razer DeathAdder V3 Pro (Alt)"), QStringLiteral("0x00C3") },
        { QStringLiteral("Razer DeathAdder V4 Pro"), QStringLiteral("0x00BF") },
        { QStringLiteral("Razer Naga V2 Pro"), QStringLiteral("0x00A8") },
        { QStringLiteral("Razer Pro Click V2"), QStringLiteral("0x00D1") },
        { QStringLiteral("Razer Pro Click V2 Vertical Edition"), QStringLiteral("0x00C8") },
        { QStringLiteral("Razer Viper Mini Signature Edition"), QStringLiteral("0x009F") },
        { QStringLiteral("Razer Viper V2 Pro"), QStringLiteral("0x00A6") },
        { QStringLiteral("Razer Viper V3 Pro"), QStringLiteral("0x00C1") },
        { QStringLiteral("Razer Viper V3 Pro SE"), QStringLiteral("0x00DF") },
        { QStringLiteral("Razer Viper V4 Pro"), QStringLiteral("0x00E6") },
    };
    return devices;
}

// Known Razer HyperSpeed Multi-Device wireless keyboard PIDs (Slot 1).
const QVector<QPair<QString, QString>> &compatibleWirelessKeyboards()
{
    static const QVector<QPair<QString, QString>> devices = {
        { QStringLiteral("Razer BlackWidow V3 Mini HyperSpeed"), QStringLiteral("0x0271") },
        { QStringLiteral("Razer BlackWidow V3 Pro"), QStringLiteral("0x025C") },
        { QStringLiteral("Razer BlackWidow V4 Low-Profile Tenkeyless HyperSpeed"), QStringLiteral("0x02D2") },
        { QStringLiteral("Razer BlackWidow V4 Mini HyperSpeed"), QStringLiteral("0x02BA") },
        { QStringLiteral("Razer BlackWidow V4 Tenkeyless HyperSpeed"), QStringLiteral("0x02D5") },
        { QStringLiteral("Razer DeathStalker V2 Pro"), QStringLiteral("0x0290") },
        { QStringLiteral("Razer DeathStalker V2 Pro Tenkeyless"), QStringLiteral("0x0296") },
    };
    return devices;
}

QString formatDeviceLabel(const QString &pid)
{
    for (const auto &entry : compatibleWirelessMice()) {
        if (entry.second.compare(pid, Qt::CaseInsensitive) == 0) {
            return QStringLiteral("%1 (%2)").arg(entry.first, entry.second);
        }
    }
    for (const auto &entry : compatibleWirelessKeyboards()) {
        if (entry.second.compare(pid, Qt::CaseInsensitive) == 0) {
            return QStringLiteral("%1 (%2)").arg(entry.first, entry.second);
        }
    }
    return pid;
}

}

PairingWidget::PairingWidget(libopenrazer::Device *device)
    : QWidget()
{
    this->device = device;

    multiDeviceReceiver = device->hasFeature("hyperpolling_multi_device");
    if (!multiDeviceReceiver) {
        try {
            multiDeviceReceiver = device->getDeviceName().compare(QStringLiteral("Razer Mouse Dock V2 Pro"), Qt::CaseInsensitive) == 0;
        } catch (const libopenrazer::DBusException &e) {
            qWarning("Failed to get device name");
        }
    }

    const bool canListPaired = device->hasFeature("hyperpolling_paired_devices");
    auto *verticalLayout = new QVBoxLayout(this);

    QFont headerFont("Arial", 15, QFont::Bold);

    QLabel *pairingHeader = new QLabel(tr("Wireless Pairing"), this);
    pairingHeader->setFont(headerFont);
    verticalLayout->addWidget(pairingHeader);

    if (canListPaired) {
        QFont subHeaderFont("Arial", 11, QFont::Bold);
        auto *pairedHeaderHBox = new QHBoxLayout();
        QLabel *pairedHeader = new QLabel(tr("Currently Paired Devices"), this);
        pairedHeader->setFont(subHeaderFont);

        auto *refreshButton = new QPushButton(tr("Refresh"), this);
        refreshButton->setIcon(QIcon::fromTheme(QStringLiteral("view-refresh-symbolic")));
        refreshButton->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        connect(refreshButton, &QPushButton::clicked, this, &PairingWidget::refreshPairedDevices);

        pairedHeaderHBox->addWidget(pairedHeader);
        pairedHeaderHBox->addStretch();
        pairedHeaderHBox->addWidget(refreshButton);
        verticalLayout->addLayout(pairedHeaderHBox);

        pairedContainer = new QWidget(this);
        pairedListLayout = new QVBoxLayout(pairedContainer);
        pairedListLayout->setContentsMargins(0, 0, 0, 0);
        verticalLayout->addWidget(pairedContainer);

        pairedHintLabel = new QLabel(tr("Unpair the current device before pairing a different wireless peripheral."), this);
        pairedHintLabel->setWordWrap(true);
        pairedHintLabel->setEnabled(false);
        pairedHintLabel->setVisible(false);
        verticalLayout->addWidget(pairedHintLabel);

        refreshTimer = new QTimer(this);
        refreshTimer->setSingleShot(true);
        connect(refreshTimer, &QTimer::timeout, this, &PairingWidget::onRefreshTimerTimeout);
    }

    pairSection = new QWidget(this);
    auto *pairSectionLayout = new QVBoxLayout(pairSection);
    pairSectionLayout->setContentsMargins(0, 0, 0, 0);

    if (canListPaired) {
        auto *separator = new QFrame(pairSection);
        separator->setFrameShape(QFrame::HLine);
        separator->setFrameShadow(QFrame::Sunken);
        pairSectionLayout->addWidget(separator);
    }

    instructionsLabel = new QLabel(pairSection);
    instructionsLabel->setWordWrap(true);
    instructionsLabel->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
    pairSectionLayout->addWidget(instructionsLabel);

    auto *selectorHBox = new QHBoxLayout();
    QLabel *selectorLabel = new QLabel(tr("Target device (PID):"), pairSection);

    deviceComboBox = new QComboBox(pairSection);
    deviceComboBox->setEditable(true);
    deviceComboBox->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    populateDeviceComboBox();

    selectorHBox->addWidget(selectorLabel);
    selectorHBox->addWidget(deviceComboBox);
    pairSectionLayout->addLayout(selectorHBox);

    auto *buttonHBox = new QHBoxLayout();
    auto *pairButton = new QPushButton(tr("Pair Device"), pairSection);
    connect(pairButton, &QPushButton::clicked, this, &PairingWidget::pairDevice);
    buttonHBox->addWidget(pairButton);

    // Only show the standalone Unpair button as a fallback for older daemons
    // that do not expose getHyperPollingPairedDevices().
    if (!canListPaired) {
        auto *unpairButton = new QPushButton(tr("Unpair Device"), pairSection);
        connect(unpairButton, &QPushButton::clicked, this, &PairingWidget::unpairDevice);
        buttonHBox->addWidget(unpairButton);
    }

    buttonHBox->addStretch();
    pairSectionLayout->addLayout(buttonHBox);
    verticalLayout->addWidget(pairSection);

    statusLabel = new QLabel(this);
    statusLabel->setWordWrap(true);
    statusLabel->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
    statusLabel->setVisible(false);
    verticalLayout->addWidget(statusLabel);

    if (canListPaired) {
        refreshPairedDevices();
    } else {
        updateInstructions(false, false);
    }

    /* Spacer to bottom */
    auto *spacer = new QSpacerItem(20, 40, QSizePolicy::Minimum, QSizePolicy::Expanding);
    verticalLayout->addItem(spacer);
}

PairingWidget::~PairingWidget() = default;

bool PairingWidget::isAvailable(libopenrazer::Device *device)
{
    return device->hasFeature("hyperpolling_pair");
}

QString PairingWidget::parsePidInput(const QString &text, const QString &selectedData, const QString &selectedText)
{
    QString candidate;
    const QString trimmed = text.trimmed();

    if (!selectedData.isEmpty() && !selectedText.isEmpty() && trimmed == selectedText.trimmed()) {
        candidate = selectedData.trimmed();
    } else {
        static const QRegularExpression parenPidRe(QStringLiteral("\\((0[xX][0-9a-fA-F]{1,4})\\)\\s*$"));
        const QRegularExpressionMatch match = parenPidRe.match(trimmed);
        if (match.hasMatch()) {
            candidate = match.captured(1);
        } else {
            candidate = trimmed;
        }
    }

    if (candidate.startsWith(QStringLiteral("0x"), Qt::CaseInsensitive)) {
        candidate = candidate.mid(2);
    }

    static const QRegularExpression hexRe(QStringLiteral("^[0-9a-fA-F]{1,4}$"));
    if (!hexRe.match(candidate).hasMatch()) {
        return QString();
    }

    bool ok = false;
    const uint value = candidate.toUInt(&ok, 16);
    if (!ok || value == 0 || value >= 0xFFFF) {
        return QString();
    }

    return QStringLiteral("0x%1").arg(QString::number(value, 16).rightJustified(4, QLatin1Char('0')).toUpper());
}

bool PairingWidget::isKeyboardPid(const QString &pid)
{
    const QString normalized = parsePidInput(pid);
    if (normalized.isEmpty()) {
        return false;
    }
    bool ok = false;
    const uint value = normalized.mid(2).toUInt(&ok, 16);
    return ok && value >= 0x0200 && value <= 0x02FF;
}

void PairingWidget::populateDeviceComboBox(bool hasMouse, bool hasKeyboard)
{
    if (deviceComboBox->lineEdit() != nullptr) {
        deviceComboBox->lineEdit()->setPlaceholderText(
                (multiDeviceReceiver && hasMouse && !hasKeyboard)
                        ? QStringLiteral("0x02D2")
                        : QStringLiteral("0x00CD"));
    }

    if (comboBoxInitialized && hasMouse == lastComboHasMouse && hasKeyboard == lastComboHasKeyboard) {
        return;
    }

    const int previousIndex = deviceComboBox->currentIndex();
    const QString previousText = deviceComboBox->currentText();
    const QString previousItemText = previousIndex >= 0 ? deviceComboBox->itemText(previousIndex) : QString();
    const QString previousData = previousIndex >= 0 ? deviceComboBox->itemData(previousIndex).toString() : QString();

    deviceComboBox->clear();

    if (!multiDeviceReceiver || !hasMouse) {
        for (const auto &entry : compatibleWirelessMice()) {
            deviceComboBox->addItem(QStringLiteral("%1 (%2)").arg(entry.first, entry.second), entry.second);
        }
    }
    if (multiDeviceReceiver && !hasKeyboard) {
        for (const auto &entry : compatibleWirelessKeyboards()) {
            deviceComboBox->addItem(QStringLiteral("%1 (%2)").arg(entry.first, entry.second), entry.second);
        }
    }

    if (comboBoxInitialized) {
        if (!previousData.isEmpty() && previousText == previousItemText) {
            const int matchingIndex = deviceComboBox->findData(previousData);
            if (matchingIndex >= 0) {
                deviceComboBox->setCurrentIndex(matchingIndex);
            }
        } else if (!previousText.trimmed().isEmpty() && previousText != previousItemText) {
            deviceComboBox->setEditText(previousText);
        }
    }

    comboBoxInitialized = true;
    lastComboHasMouse = hasMouse;
    lastComboHasKeyboard = hasKeyboard;
}

void PairingWidget::updateInstructions(bool hasMouse, bool hasKeyboard)
{
    if (instructionsLabel == nullptr) {
        return;
    }
    if (multiDeviceReceiver && hasMouse && !hasKeyboard) {
        instructionsLabel->setText(tr("Select a compatible wireless keyboard or enter its 4-digit hex USB Product ID (for example, 0x02D2).\n\n"
                                      "Unplug the keyboard's USB cable and original dongle, switch it to 2.4 GHz mode (indicator flashing white), "
                                      "and click Pair Device. Discovery takes about 12-15 seconds."));
    } else if (multiDeviceReceiver && !hasMouse && !hasKeyboard) {
        instructionsLabel->setText(tr("Select a compatible wireless mouse or keyboard, or enter its 4-digit hex USB Product ID (for example, 0x00CD or 0x02D2).\n\n"
                                      "For mice, hold Left Click, Right Click, and Middle Click for 3-5 seconds until the LED flashes rapidly. "
                                      "For keyboards, unplug USB and the original dongle and switch to 2.4 GHz mode (discovery takes ~12-15 seconds)."));
    } else {
        instructionsLabel->setText(tr("Select a compatible wireless device or enter its 4-digit hex USB Product ID (for example, 0x00CD).\n\n"
                                      "Before clicking Pair Device, put your wireless device into 2.4 GHz pairing mode (on supported mice, hold Left Click, "
                                      "Right Click, and Middle Click for 3-5 seconds until the indicator LED flashes rapidly)."));
    }
}

void PairingWidget::stopPendingRefresh()
{
    if (refreshTimer != nullptr) {
        refreshTimer->stop();
    }
    remainingRefreshChecks = 0;
    pendingPairPid.clear();
}

void PairingWidget::onRefreshTimerTimeout()
{
    if (remainingRefreshChecks > 0) {
        --remainingRefreshChecks;
    }
    refreshPairedDevices();
    if (remainingRefreshChecks > 0 && refreshTimer != nullptr) {
        refreshTimer->start(followUpRefreshIntervalMs);
    } else if (!pendingPairPid.isEmpty()) {
        if (statusLabel != nullptr) {
            statusLabel->setText(tr("Pairing for %1 has not completed yet. Click Refresh to check again.").arg(pendingPairPid));
            statusLabel->setVisible(true);
        }
        pendingPairPid.clear();
    }
}

void PairingWidget::refreshPairedDevices()
{
    if (pairedListLayout == nullptr) {
        return;
    }

    while (QLayoutItem *item = pairedListLayout->takeAt(0)) {
        if (QWidget *w = item->widget()) {
            w->hide();
            w->setParent(nullptr);
            w->deleteLater();
        }
        delete item;
    }

    QStringList pairedPids;
    try {
        pairedPids = device->getHyperPollingPairedDevices();
    } catch (const libopenrazer::DBusException &e) {
        qWarning("Failed to get paired wireless devices");
        auto *errLabel = new QLabel(tr("Failed to query paired devices."), pairedContainer);
        errLabel->setEnabled(false);
        pairedListLayout->addWidget(errLabel);
        if (pairSection != nullptr) {
            pairSection->setVisible(true);
        }
        if (pairedHintLabel != nullptr) {
            pairedHintLabel->setVisible(false);
        }
        return;
    }

    const int maxSlots = multiDeviceReceiver ? 2 : 1;
    bool hasMouse = false;
    bool hasKeyboard = false;
    for (const QString &rawPid : pairedPids) {
        if (isKeyboardPid(rawPid)) {
            hasKeyboard = true;
        } else {
            hasMouse = true;
        }
    }
    hasPairedMouse = hasMouse;
    hasPairedKeyboard = hasKeyboard;

    const bool hasPaired = !pairedPids.isEmpty();
    const bool allSlotsFull = multiDeviceReceiver ? ((hasMouse && hasKeyboard) || pairedPids.size() >= maxSlots) : hasPaired;

    populateDeviceComboBox(hasMouse, hasKeyboard);
    updateInstructions(hasMouse, hasKeyboard);

    if (pairSection != nullptr) {
        pairSection->setVisible(!allSlotsFull);
    }
    if (pairedHintLabel != nullptr) {
        if (multiDeviceReceiver) {
            pairedHintLabel->setText(tr("All pairing slots are occupied. Unpair a device above to pair a different wireless peripheral."));
        } else {
            pairedHintLabel->setText(tr("Unpair the current device before pairing a different wireless peripheral."));
        }
        pairedHintLabel->setVisible(allSlotsFull);
    }
    if (allSlotsFull || pairedPids.size() > lastPairedCount) {
        stopPendingRefresh();
        if (statusLabel != nullptr) {
            statusLabel->clear();
            statusLabel->setVisible(false);
        }
    }
    lastPairedCount = pairedPids.size();

    if (!hasPaired) {
        auto *emptyLabel = new QLabel(tr("No wireless devices currently paired."), pairedContainer);
        emptyLabel->setEnabled(false);
        pairedListLayout->addWidget(emptyLabel);
        return;
    }

    for (const QString &rawPid : pairedPids) {
        const QString normalized = parsePidInput(rawPid);
        const QString pid = normalized.isEmpty() ? rawPid.trimmed() : normalized;

        auto *rowWidget = new QWidget(pairedContainer);
        auto *rowLayout = new QHBoxLayout(rowWidget);
        rowLayout->setContentsMargins(0, 2, 0, 2);

        auto *nameLabel = new QLabel(formatDeviceLabel(pid), rowWidget);
        auto *unpairBtn = new QPushButton(tr("Unpair"), rowWidget);
        unpairBtn->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        connect(unpairBtn, &QPushButton::clicked, this, [this, pid]() {
            unpairPid(pid);
        });

        rowLayout->addWidget(nameLabel);
        rowLayout->addStretch();
        rowLayout->addWidget(unpairBtn);
        pairedListLayout->addWidget(rowWidget);
    }
}

QString PairingWidget::selectedPid()
{
    const int idx = deviceComboBox->currentIndex();
    const QString selectedData = idx >= 0 ? deviceComboBox->itemData(idx).toString() : QString();
    const QString selectedText = idx >= 0 ? deviceComboBox->itemText(idx) : QString();
    const QString pid = parsePidInput(deviceComboBox->currentText(), selectedData, selectedText);

    if (pid.isEmpty()) {
        util::showError(tr("Please select a device or enter a valid 4-digit hexadecimal USB Product ID (for example, 0x00CD)."));
    }

    return pid;
}

void PairingWidget::pairDevice()
{
    const QString pid = selectedPid();
    if (pid.isEmpty()) {
        return;
    }

    const bool isKbd = multiDeviceReceiver && isKeyboardPid(pid);
    if (multiDeviceReceiver) {
        if (isKbd && hasPairedKeyboard) {
            util::showError(tr("A wireless keyboard is already paired. Unpair it before pairing another keyboard."));
            return;
        }
        if (!isKbd && hasPairedMouse) {
            util::showError(tr("A wireless mouse is already paired. Unpair it before pairing another mouse."));
            return;
        }
    }

    try {
        device->setHyperPollingPair(pid);
        stopPendingRefresh();
        if (isKbd) {
            statusLabel->setText(tr("Scanning for wireless keyboard %1. Keep it unplugged in 2.4 GHz mode near the receiver (takes ~12-15 seconds).").arg(pid));
            statusLabel->setVisible(true);
            if (refreshTimer != nullptr) {
                pendingPairPid = pid;
                remainingRefreshChecks = 2;
                followUpRefreshIntervalMs = 4000;
                refreshTimer->start(13000);
            }
        } else {
            statusLabel->setText(tr("Pairing initiated for %1. Keep your wireless device in pairing mode until it connects.").arg(pid));
            statusLabel->setVisible(true);
            if (refreshTimer != nullptr) {
                pendingPairPid = pid;
                remainingRefreshChecks = 2;
                followUpRefreshIntervalMs = 4000;
                refreshTimer->start(5000);
            }
        }
    } catch (const libopenrazer::DBusException &e) {
        stopPendingRefresh();
        statusLabel->clear();
        statusLabel->setVisible(false);
        qWarning("Failed to initiate wireless pairing");
        util::showError(tr("Failed to initiate wireless pairing."));
    }
}

void PairingWidget::unpairPid(const QString &pid)
{
    stopPendingRefresh();

    try {
        device->setHyperPollingUnpair(pid);
        if (device->hasFeature("hyperpolling_paired_devices")) {
            statusLabel->clear();
            statusLabel->setVisible(false);
            refreshPairedDevices();
        } else {
            statusLabel->setText(tr("Unpair request sent for %1.").arg(pid));
            statusLabel->setVisible(true);
        }
    } catch (const libopenrazer::DBusException &e) {
        statusLabel->clear();
        statusLabel->setVisible(false);
        qWarning("Failed to unpair wireless device");
        util::showError(tr("Failed to unpair wireless device."));
    }
}

void PairingWidget::unpairDevice()
{
    const QString pid = selectedPid();
    if (pid.isEmpty()) {
        return;
    }
    unpairPid(pid);
}
