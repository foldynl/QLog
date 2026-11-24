#ifndef QLOG_UI_HEARDMERUNTIMEPROVIDER_H
#define QLOG_UI_HEARDMERUNTIMEPROVIDER_H

class OnlineMapWidget;
class RuntimeContext;
class RuntimeProvider;

RuntimeProvider *createHeardMeRuntimeProvider(OnlineMapWidget *map);
void registerHeardMeRuntimeProvider(RuntimeContext &context, OnlineMapWidget &map);

#endif // QLOG_UI_HEARDMERUNTIMEPROVIDER_H
