#include "data/StationRuntimeProvider.h"

// These SQL/controller tests do not create the runtime bridge.
RuntimeProvider *createStationRuntimeProvider(StationProfilesManager *) { return nullptr; }
