#pragma once

#include <QObject>

class TestCore : public QObject {
    Q_OBJECT

private slots:
    void testBuildVideoArgs();
    void testBuildAudioArgs();
    void testBuildAdvancedArgs();
    void testParseProgressLines();
    void testParseDestinationAndStage();
    void testParseMediaInfoSingleVideo();
    void testParseMediaInfoPlaylist();
    void testDownloadManagerEndToEnd();
};
