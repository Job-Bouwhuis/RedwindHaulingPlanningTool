#pragma once

#include "Core/Models/Models.h"
#include "Core/World/SourceDataModels.h"
#include "Core/World/WorldModel.h"

#include <QWidget>
#include <vector>

class QLabel;
class QComboBox;
class QCheckBox;
class QListWidget;
class QSpinBox;
class QTableWidget;
class QPushButton;

class ContractPanel final : public QWidget
{
    Q_OBJECT

public:
    explicit ContractPanel(QWidget *parent = nullptr);

    [[nodiscard]] const pyro::core::ContractSet &contractSet() const noexcept;
    [[nodiscard]] const pyro::core::ContractSet &dropoffSet() const noexcept;
    [[nodiscard]] int maxBoxSizeScu() const noexcept;
    [[nodiscard]] int estimatedBoxesPerContract() const noexcept;
    [[nodiscard]] const std::vector<pyro::core::Station> &stations() const noexcept;

public slots:
    void resetCounts();
    void selectStation(const QString &stationId);
    void setStationCounts(const QString &stationId, int pickupCount, int dropoffCount);
    void setSourceContractReviews(const std::vector<pyro::core::HaulingContractReview> &reviews);
    void setWorldMapData(const pyro::core::WorldMapData &world);
    void assignSelectedContractEndpoint(const QString &locationId, bool dropoff);

signals:
    void stationSelectionRequested(const QString &stationId);
    void contractCountsChanged();

private:
    void updateTotal();
    void resetAll();
    void rebuildStationRows();
    void updateIdentifiedContracts();
    void renderSourceContractReviews();

    pyro::core::ContractSet contracts_;
    pyro::core::ContractSet dropoffs_;
    std::vector<pyro::core::Station> stations_;
    std::vector<pyro::core::Station> contractLocations_;
    QComboBox *maxBoxSizeSelector_ = nullptr;
    QSpinBox *estimatedBoxesSelector_ = nullptr;
    QTableWidget *stationsTable_ = nullptr;
    QTableWidget *contractsTable_ = nullptr;
    QPushButton *addContractButton_ = nullptr;
    std::map<pyro::core::EntityId, int> helperPickupCounts_;
    std::map<pyro::core::EntityId, int> helperDropoffCounts_;
    bool updatingContracts_ = false;
    QListWidget *sourceContractReviewList_ = nullptr;
    QCheckBox *haulingMissionTypeFilter_ = nullptr;
    std::vector<pyro::core::HaulingContractReview> sourceContractReviews_;
    QLabel *totalLabel_ = nullptr;
};
