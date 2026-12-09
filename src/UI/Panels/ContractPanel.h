#pragma once

#include "Core/Models/Models.h"
#include "Core/World/SourceDataModels.h"

#include <QWidget>

class QLabel;
class QComboBox;
class QListWidget;
class QSpinBox;
class QTableWidget;

class ContractPanel final : public QWidget
{
    Q_OBJECT

public:
    explicit ContractPanel(QWidget *parent = nullptr);

    [[nodiscard]] const pyro::core::ContractSet &contractSet() const noexcept;
    [[nodiscard]] const pyro::core::ContractSet &dropoffSet() const noexcept;
    [[nodiscard]] int maxBoxSizeScu() const noexcept;
    [[nodiscard]] int estimatedBoxesPerContract() const noexcept;

public slots:
    void resetCounts();
    void selectStation(const QString &stationId);
    void setStationCounts(const QString &stationId, int pickupCount, int dropoffCount);
    void setSourceContractReviews(const std::vector<pyro::core::HaulingContractReview> &reviews);

signals:
    void stationSelectionRequested(const QString &stationId);
    void contractCountsChanged();

private:
    void updateTotal();
    void resetAll();

    pyro::core::ContractSet contracts_;
    pyro::core::ContractSet dropoffs_;
    QComboBox *maxBoxSizeSelector_ = nullptr;
    QSpinBox *estimatedBoxesSelector_ = nullptr;
    QTableWidget *stationsTable_ = nullptr;
    QListWidget *sourceContractReviewList_ = nullptr;
    QLabel *totalLabel_ = nullptr;
};
