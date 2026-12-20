#pragma once

#include "Core/Models/Models.h"
#include "Core/Persistence/FleetProfileStore.h"
#include "Core/Persistence/ShipPrefabStore.h"
#include "Core/World/SourceDataModels.h"

#include <QWidget>

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;

class FleetPanel final : public QWidget
{
    Q_OBJECT

public:
    explicit FleetPanel(QWidget *parent = nullptr);
    void setSourceShips(const std::vector<pyro::core::SourceShip> &ships);

private:
    void refreshProfiles();
    void loadProfile(const pyro::core::EntityId &profileId);
    void renderShips(int selectedRow = -1);
    void readShipsFromTable();
    void updateCapacitySummary();
    void setDirty(bool dirty);
    bool confirmDiscardChanges(const QString &action);
    bool saveCurrentProfile();
    void createFleet();
    void duplicateFleet();
    void deleteCurrentProfile();
    void addShip();
    void addShipFromPrefab();
    void saveSelectedShipAsPrefab();
    void manageShipPrefabs();
    void showQuickAddDialog();
    void saveSelectedShipAsQuickAdd();
    void quickAddSavedShip();
    void updateShipPreview();
    void removeSelectedShip();
    void moveSelectedShip(int offset);
    void updateShipCapacity(int row, int capacity);
    void updateShipTravelSpeed(int row, double speed);
    void updateShipName(int row, const QString &name);
    void showStatus(const QString &message, bool isError = false);

    pyro::core::FleetProfileStore profileStore_;
    pyro::core::ShipPrefabStore prefabStore_;
    std::vector<pyro::core::SourceShip> sourceShips_;
    pyro::core::Fleet activeFleet_;
    bool dirty_ = false;
    bool activeFleetIsSaved_ = false;
    std::optional<pyro::core::Ship> quickAddShipTemplate_;

    QComboBox *profileSelector_ = nullptr;
    QLineEdit *fleetName_ = nullptr;
    QPushButton *deleteProfileButton_ = nullptr;
    QTableWidget *shipsTable_ = nullptr;
    QLabel *capacitySummary_ = nullptr;
    QLabel *shipPreviewLabel_ = nullptr;
    QLabel *statusLabel_ = nullptr;
};
