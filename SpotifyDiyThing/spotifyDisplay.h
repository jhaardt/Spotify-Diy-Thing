#ifndef SPOTIFYDISPLAY_H
#define SPOTIFYDISPLAY_H

#include <string.h>

class SpotifyDisplay {
  public:
    virtual void displaySetup(SpotifyArduino *spotifyObj) = 0;

    virtual void showDefaultScreen() = 0;

    // Track related
    virtual void displayTrackProgress(long progress, long duration) = 0;
    virtual void printCurrentlyPlayingToScreen(CurrentlyPlaying currentlyPlaying) = 0;

    //Probably Touch screen related
    virtual void checkForInput() =0;

    //Image Related
    virtual void clearImage()= 0;
    virtual boolean processImageInfo (CurrentlyPlaying currentlyPlaying)=0;
    virtual int displayImage() = 0;
    virtual void setPlaybackPaused(bool paused) = 0;

    virtual void drawWifiManagerMessage(WiFiManager *myWiFiManager) = 0;
    virtual void drawRefreshTokenMessage() = 0;

    bool setAlbumArtUrl(const char* albumArtUrl){
      if (albumArtUrl == NULL)
      {
        return false;
      }

      size_t urlLength = strlen(albumArtUrl);
      if (urlLength == 0 || urlLength >= sizeof(_albumArtUrl))
      {
        return false;
      }

      memcpy(_albumArtUrl, albumArtUrl, urlLength + 1);
      return true;
    }

    const char* getAlbumArtUrl() const {
      return _albumArtUrl;
    }

    bool isSameAlbum(const char* albumArtUrl) const {
      return albumArtUrl != NULL && strcmp(_albumArtUrl, albumArtUrl) == 0;
    }

    bool clearAlbumArtInfo() {
      if (_albumArtUrl[0] == '\0' && !albumDisplayed)
      {
        return false;
      }

      _albumArtUrl[0] = '\0';
      albumDisplayed = false;
      return true;
    }

    void setWidth(int w) {
      screenWidth = w;
      screenCenterX = screenWidth / 2;
    }

    void setHeight(int h) {
      screenHeight = h;
    }

    void setImageHeight(int h) {
      imageHeight = h;
    }

    void setImageWidth(int w) {
      imageWidth = w;
    }

  protected:
    bool selectAlbumImage(CurrentlyPlaying currentlyPlaying, int preferredIndex, SpotifyImage &selectedImage) const {
      int imageCount = currentlyPlaying.numImages;
      if (imageCount > SPOTIFY_NUM_ALBUM_IMAGES)
      {
        imageCount = SPOTIFY_NUM_ALBUM_IMAGES;
      }
      if (imageCount <= 0)
      {
        return false;
      }

      if (preferredIndex < 0)
      {
        preferredIndex = 0;
      }
      else if (preferredIndex >= imageCount)
      {
        preferredIndex = imageCount - 1;
      }

      for (int i = preferredIndex; i >= 0; i--)
      {
        const char *url = currentlyPlaying.albumImages[i].url;
        if (url != NULL && url[0] != '\0' && strlen(url) < sizeof(_albumArtUrl))
        {
          selectedImage = currentlyPlaying.albumImages[i];
          return true;
        }
      }

      for (int i = preferredIndex + 1; i < imageCount; i++)
      {
        const char *url = currentlyPlaying.albumImages[i].url;
        if (url != NULL && url[0] != '\0' && strlen(url) < sizeof(_albumArtUrl))
        {
          selectedImage = currentlyPlaying.albumImages[i];
          return true;
        }
      }

      return false;
    }

    int screenWidth;
    int screenHeight;
    int screenCenterX;
    int imageWidth;
    int imageHeight;
    SpotifyArduino *spotify_display;
    char _albumArtUrl[200];
    boolean albumDisplayed = false;
    bool playbackPausedOverlayVisible = false;
};
#endif
