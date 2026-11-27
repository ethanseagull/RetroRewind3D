#include "KartParamFileManager.hh"

namespace Kinoko::Kart {

/// @addr{0x80591C9C}
void KartParamFileManager::clear() {
    m_kartParam.clear();
    m_driverParam.clear();
    m_bikeDispParam.clear();
    m_kartDispParam.clear();
    m_kartCameraParam.clear();
}

/// @addr{0x805919F4}
/// @brief Loads and validates the kart parameter files.
void KartParamFileManager::init() {
    m_kartParam.load("kartParam.bin");
    m_driverParam.load("driverParam.bin");
    m_bikeDispParam.load("bikePartsDispParam.bin");
    m_kartDispParam.load("kartPartsDispParam.bin");
    m_kartCameraParam.load("kartCameraParam.bin");
    if (!validate()) {
        PANIC("Parameter files could not be validated!");
    }
}

EGG::RamStream KartParamFileManager::getDriverStream(Character character) const {
    // Retail Kart::ComputeStats (PAL 0x80592100..0x80592160): characters past Rosalina use
    // entry 23 + (id - 23) / 6, and quotients above 2 fall back to 23. With the retail ids
    // this is not one entry per Mii size: e.g. Large Mii Outfit C Female (41) and the three
    // plain Mii ids use entry 23.
    s32 idx = static_cast<s32>(character);
    if (idx > 23) {
        s32 q = (idx - 23) / 6;
        if (q > 2) {
            q = 0;
        }
        idx = 23 + q;
    }

    auto *file = reinterpret_cast<ParamFile<KartParam::Stats> *>(m_driverParam.file);
    ASSERT(file);
    return EGG::RamStream(&file->params[idx], sizeof(KartParam::Stats));
}

EGG::RamStream KartParamFileManager::getVehicleStream(Vehicle vehicle) const {
    if (vehicle >= Vehicle::Max) {
        PANIC("Uh oh.");
    }

    s32 idx = static_cast<s32>(vehicle);
    auto *file = reinterpret_cast<ParamFile<KartParam::Stats> *>(m_kartParam.file);
    ASSERT(file);
    return EGG::RamStream(&file->params[idx], sizeof(KartParam::Stats));
}

EGG::RamStream KartParamFileManager::getHitboxStream(Vehicle vehicle) const {
    if (vehicle >= Vehicle::Max) {
        PANIC("Uh oh.");
    }

    auto *resourceManager = System::ResourceManager::Instance();
    size_t size;

    auto *file = resourceManager->getBsp(vehicle, &size);
    ASSERT(file);
    ASSERT(size == sizeof(BSP));
    return EGG::RamStream(file, size);
}

EGG::RamStream KartParamFileManager::getBikeDispParamsStream(Vehicle vehicle) const {
    if (vehicle < Vehicle::Standard_Bike_S || vehicle >= Vehicle::Max) {
        PANIC("Uh oh.");
    }

    // We need to index at the correct offset
    constexpr u32 KART_MAX = 18;
    s32 idx = static_cast<s32>(vehicle) - KART_MAX;

    auto *file = reinterpret_cast<ParamFile<KartParam::BikeDisp> *>(m_bikeDispParam.file);
    ASSERT(file);
    return EGG::RamStream(&file->params[idx], sizeof(KartParam::BikeDisp));
}

EGG::RamStream KartParamFileManager::getKartDispParamsStream(Vehicle vehicle) const {
    if (vehicle < Vehicle::Standard_Kart_S || vehicle > Vehicle::Honeycoupe) {
        PANIC("Uh oh.");
    }

    s32 idx = static_cast<s32>(vehicle);

    auto *file = reinterpret_cast<ParamFile<KartParam::KartDisp> *>(m_kartDispParam.file);
    ASSERT(file);
    return EGG::RamStream(&file->params[idx], sizeof(KartParam::KartDisp));
}

EGG::RamStream KartParamFileManager::getKartCameraStream(Character character) const {
    WeightClass weightClass = CharacterToWeight(character);
    if (weightClass == WeightClass::Invalid) {
        PANIC("Invalid weight class when getting KartCamera stream");
    }

    auto *file = reinterpret_cast<KartParam::KartCameraParam *>(m_kartCameraParam.file);
    ASSERT(file);

    // We skip 1 to get 16:9 (s_cameraColumn 0: 4:3)
    return EGG::RamStream(file + static_cast<u32>(weightClass) * 4 + (s_cameraColumn ? 1 : 0),
            sizeof(KartParam::KartCameraParam));
}

KartParamFileManager *KartParamFileManager::CreateInstance() {
    ASSERT(!s_instance);
    s_instance = EGG::egg_new<KartParamFileManager>();
    return s_instance;
}

void KartParamFileManager::DestroyInstance() {
    ASSERT(s_instance);
    auto *instance = s_instance;
    s_instance = nullptr;
    EGG::egg_delete(instance);
}

KartParamFileManager::KartParamFileManager() {
    init();
}

KartParamFileManager::~KartParamFileManager() {
    if (s_instance) {
        s_instance = nullptr;
        WARN("KartParamFileManager instance not explicitly handled!");
    }
}

/// @brief Performs a few checks to make sure the files were loaded successfully.
bool KartParamFileManager::validate() const {
    // Validate kartParam.bin
    if (!m_kartParam.file || m_kartParam.size == 0) {
        return false;
    }

    auto *kartFile = reinterpret_cast<ParamFile<KartParam::Stats> *>(m_kartParam.file);
    if (m_kartParam.size != parse<u32>(kartFile->count) * sizeof(KartParam::Stats) + 4) {
        return false;
    }

    // Validate driverParam.bin
    if (!m_driverParam.file || m_driverParam.size == 0) {
        return false;
    }

    auto *driverFile = reinterpret_cast<ParamFile<KartParam::Stats> *>(m_driverParam.file);
    if (m_driverParam.size != parse<u32>(driverFile->count) * sizeof(KartParam::Stats) + 4) {
        return false;
    }

    // Validate bikePartsDispParam.bin
    if (!m_bikeDispParam.file || m_bikeDispParam.size == 0) {
        return false;
    }

    auto *bikeDispFile = reinterpret_cast<ParamFile<KartParam::BikeDisp> *>(m_bikeDispParam.file);
    if (m_bikeDispParam.size != parse<u32>(bikeDispFile->count) * sizeof(KartParam::BikeDisp) + 4) {
        return false;
    }

    // Validate kartPartsDispParam.bin
    if (!m_kartDispParam.file || m_kartDispParam.size == 0) {
        return false;
    }

    auto *kartDispFile = reinterpret_cast<ParamFile<KartParam::KartDisp> *>(m_kartDispParam.file);
    if (m_kartDispParam.size != parse<u32>(kartDispFile->count) * sizeof(KartParam::KartDisp) + 4) {
        return false;
    }

    // Validate kartCameraParam.bin
    if (!m_kartCameraParam.file || m_kartCameraParam.size == 0) {
        return false;
    }

    return true;
}

KartParamFileManager *KartParamFileManager::s_instance = nullptr;

} // namespace Kinoko::Kart
