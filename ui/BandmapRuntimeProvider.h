#ifndef QLOG_UI_BANDMAPRUNTIMEPROVIDER_H
#define QLOG_UI_BANDMAPRUNTIMEPROVIDER_H

class BandmapWidget;
class RuntimeContext;
class RuntimeProvider;

RuntimeProvider *createBandmapRuntimeProvider(BandmapWidget *bandmap);
void registerBandmapRuntimeProvider(RuntimeContext &context, BandmapWidget &bandmap);

#endif // QLOG_UI_BANDMAPRUNTIMEPROVIDER_H
