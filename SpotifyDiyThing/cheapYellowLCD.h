#include "spotifyDisplay.h"

#include "touchScreen.h"

#include <TFT_eSPI.h>
// A library for checking if the reset button has been pressed twice
// Can be used to enable config mode
// Can be installed from the library manager (Search for "ESP_DoubleResetDetector")
// https://github.com/khoih-prog/ESP_DoubleResetDetector

#include <JPEGDEC.h>
// Library for decoding Jpegs from the API responses
//
// Can be installed from the library manager (Search for "JPEGDEC")
// https://github.com/bitbank2/JPEGDEC

// -------------------------------
// Putting this stuff outside the class because
// I can't easily pass member functions in as callbacks for jpegdec

// -------------------------------

TFT_eSPI tft = TFT_eSPI();
JPEGDEC jpeg;
TFT_eSprite textSprite = TFT_eSprite(&tft); // allocated only while scrolling text

const char *ALBUM_ART = "/album.jpg";

// This next function will be called during decoding of the jpeg file to
// render each block to the Matrix.  If you use a different display
// you will need to adapt this function to suit.
int JPEGDraw(JPEGDRAW *pDraw)
{
  // Stop further decoding as image is running off bottom of screen
  if (pDraw->y >= tft.height())
    return 0;

  tft.pushImage(pDraw->x, pDraw->y, pDraw->iWidth, pDraw->iHeight, pDraw->pPixels);
  return 1;
}

fs::File myfile;

void *myOpen(const char *filename, int32_t *size)
{
  myfile = SPIFFS.open(filename);
  if (!myfile)
  {
    *size = 0;
    return nullptr;
  }
  *size = myfile.size();
  return &myfile;
}
void myClose(void *handle)
{
  if (myfile)
    myfile.close();
}
int32_t myRead(JPEGFILE *handle, uint8_t *buffer, int32_t length)
{
  if (!myfile)
    return 0;
  return myfile.read(buffer, length);
}
int32_t mySeek(JPEGFILE *handle, int32_t position)
{
  if (!myfile)
    return 0;
  return myfile.seek(position);
}

class CheapYellowDisplay : public SpotifyDisplay
{
public:
  void displaySetup(SpotifyArduino *spotifyObj)
  {

    spotify_display = spotifyObj;

    touchSetup(spotifyObj);

    Serial.println("cyd display setup");
    setWidth(320);
    setHeight(240);

    setImageHeight(150);
    setImageWidth(150);

    // Start the tft display and set it to black
    tft.init();
    tft.setRotation(1);
    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
  }

  void showDefaultScreen()
  {
    progressFrameDrawn = false;
    lastBarXWidth = -1;
    tft.fillScreen(TFT_BLACK);

    drawTouchButtons(false, false);
  }

  void displayTrackProgress(long progress, long duration)
  {
    if (duration <= 0)
    {
      return;
    }

    int maxBarWidth = screenWidth - 40;
    if (maxBarWidth <= 0)
    {
      return;
    }

    long clampedProgress = constrain(progress, 0L, duration);
    int barXWidth = (int)(((int64_t)clampedProgress * maxBarWidth) / duration);
    int progressStartY = 150 + 5;

    if (!progressFrameDrawn)
    {
      tft.drawRect(19, progressStartY, screenWidth - 38, 20, TFT_WHITE);
      tft.fillRect(20, progressStartY + 1, maxBarWidth, 18, TFT_BLACK);
      if (barXWidth > 0)
      {
        tft.fillRect(20, progressStartY + 1, barXWidth, 18, TFT_WHITE);
      }
      progressFrameDrawn = true;
      lastBarXWidth = barXWidth;
      return;
    }

    if (barXWidth == lastBarXWidth)
    {
      return;
    }

    if (barXWidth > lastBarXWidth)
    {
      tft.fillRect(20 + lastBarXWidth, progressStartY + 1, barXWidth - lastBarXWidth, 18, TFT_WHITE);
    }
    else
    {
      tft.fillRect(20 + barXWidth, progressStartY + 1, lastBarXWidth - barXWidth, 18, TFT_BLACK);
    }
    lastBarXWidth = barXWidth;
  }

  void printCurrentlyPlayingToScreen(CurrentlyPlaying currentlyPlaying)
  {
    stopTextScroll();

    int maxTextWidth = textViewWidth();
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.fillRect(0, textStartY, screenWidth, screenHeight - textStartY, TFT_BLACK);

    const char *trackName = currentlyPlaying.trackName != NULL ? currentlyPlaying.trackName : "";
    const char *artistName = (currentlyPlaying.numArtists > 0 && currentlyPlaying.artists[0].artistName != NULL)
                                 ? currentlyPlaying.artists[0].artistName
                                 : "";
    const char *albumName = currentlyPlaying.albumName != NULL ? currentlyPlaying.albumName : "";
    if (albumName[0] != '\0' && strcasecmp(trackName, albumName) == 0)
    {
      albumName = "";
    }

    setLine(0, trackName, maxTextWidth);
    setLine(1, artistName, maxTextWidth);
    setLine(2, albumName, maxTextWidth);

    for (int i = 0; i < NUM_LINES; i++)
    {
      drawFittedLine(i);
    }
  }

  void checkForInput()
  {
    updateTextScroll();

    int imagePosition = screenCenterX - (imageWidth / 2);
    if (millis() > touchScreenCoolDownTime &&
        handleTouched(imagePosition, 0, imageWidth, imageHeight, albumDisplayed))
    {
      if (textAreaTouched)
      {
        handleTextTap();
        touchScreenCoolDownTime = millis() + textTapCoolDownInterval;
        return;
      }

      if (albumCoverStatus)
      {
        toggleSpotifyPlayback();
      }
      else
      {
        drawTouchButtons(previousTrackStatus, nextTrackStatus);
        if (previousTrackStatus)
        {
          navigateTrack(false);
        }
        else if (nextTrackStatus)
        {
          navigateTrack(true);
        }
        drawTouchButtons(false, false);
      }
      touchScreenCoolDownTime = millis() + touchScreenCoolDownInterval; // Cool the touch off
    }
  }

  // Image Related
  void clearImage()
  {
    int imagePosition = screenCenterX - (imageWidth / 2);
    tft.fillRect(imagePosition, 0, imageWidth + 2, imageHeight, TFT_BLACK);
    playbackPausedOverlayVisible = false;
  }

  boolean processImageInfo(CurrentlyPlaying currentlyPlaying)
  {
    int imageCount = currentlyPlaying.numImages;
    if (imageCount > SPOTIFY_NUM_ALBUM_IMAGES)
    {
      imageCount = SPOTIFY_NUM_ALBUM_IMAGES;
    }

    SpotifyImage selectedImage;
    int preferredIndex = imageCount > 1 ? imageCount - 2 : 0;
    if (!selectAlbumImage(currentlyPlaying, preferredIndex, selectedImage))
    {
      return clearAlbumArtInfo();
    }

    if (!albumDisplayed || !isSameAlbum(selectedImage.url))
    {
      albumDisplayed = false;
      if (setAlbumArtUrl(selectedImage.url))
      {
        setImageHeight(selectedImage.height > 0 ? max(1, selectedImage.height / 2) : 150);
        setImageWidth(selectedImage.width > 0 ? max(1, selectedImage.width / 2) : 150);
        return true;
      }

      return clearAlbumArtInfo();
    }

    return false;
  }

  int displayImage()
  {
    if (getAlbumArtUrl()[0] == '\0')
    {
      return 0;
    }

    int imageStatus = displayImageUsingFile(_albumArtUrl);
    Serial.print("imageStatus: ");
    Serial.println(imageStatus);
    if (imageStatus == 1)
    {
      albumDisplayed = true;
      playbackPausedOverlayVisible = false;
      return imageStatus;
    }

    return imageStatus;
  }

  void setPlaybackPaused(bool paused)
  {
    if (!albumDisplayed || getAlbumArtUrl()[0] == '\0' || paused == playbackPausedOverlayVisible)
    {
      return;
    }

    if (!paused)
    {
      if (drawImagefromFile(ALBUM_ART) == 1)
      {
        playbackPausedOverlayVisible = false;
      }
      return;
    }

    int iconSize = imageWidth < imageHeight ? imageWidth : imageHeight;
    iconSize /= 3;
    if (iconSize > 48)
    {
      iconSize = 48;
    }
    if (iconSize < 12)
    {
      iconSize = 12;
    }

    int centerY = imageHeight / 2;
    tft.fillRoundRect(screenCenterX - iconSize / 2, centerY - iconSize / 2, iconSize, iconSize, 6, TFT_BLACK);

    int barWidth = iconSize / 6;
    if (barWidth < 2)
    {
      barWidth = 2;
    }
    int barHeight = iconSize / 2;
    int barY = centerY - barHeight / 2;
    tft.fillRect(screenCenterX - barWidth - 2, barY, barWidth, barHeight, TFT_WHITE);
    tft.fillRect(screenCenterX + 2, barY, barWidth, barHeight, TFT_WHITE);
    playbackPausedOverlayVisible = true;
  }

  void drawWifiManagerMessage(WiFiManager *myWiFiManager)
  {
    progressFrameDrawn = false;
    lastBarXWidth = -1;
    Serial.println("Entered Conf Mode");
    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.drawCentreString("Entered Conf Mode:", screenCenterX, 5, 2);
    tft.drawString("Connect to the following WIFI AP:", 5, 28, 2);
    tft.setTextColor(TFT_BLUE, TFT_BLACK);
    tft.drawString(myWiFiManager->getConfigPortalSSID(), 20, 48, 2);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.drawString("Password:", 5, 64, 2);
    tft.setTextColor(TFT_BLUE, TFT_BLACK);
    tft.drawString("thing123", 20, 82, 2);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);

    tft.drawString("If it doesn't AutoConnect, use this IP:", 5, 110, 2);
    tft.setTextColor(TFT_BLUE, TFT_BLACK);
    tft.drawString(WiFi.softAPIP().toString(), 20, 128, 2);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
  }

  void drawRefreshTokenMessage()
  {
    progressFrameDrawn = false;
    lastBarXWidth = -1;
    Serial.println("Refresh Token Mode");
    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.drawCentreString("Refresh Token Mode:", screenCenterX, 5, 2);
    tft.drawString("You need to authorize this device to use", 5, 28, 2);
    tft.drawString("your spotify account.", 5, 46, 2);

    tft.drawString("Visit the following address and follow", 5, 82, 2);
    tft.drawString("the instrucitons:", 5, 100, 2);
    tft.setTextColor(TFT_BLUE, TFT_BLACK);
    tft.drawString(WiFi.localIP().toString(), 10, 128, 2);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
  }

private:
  unsigned long touchScreenCoolDownInterval = 200; // How long after a touch press do we accept another (0.2 seconds). There is also an APi request inbetween
  unsigned long touchScreenCoolDownTime = 0;       // time when cool down has expired
  bool progressFrameDrawn = false;
  int lastBarXWidth = -1;

  void navigateTrack(bool next)
  {
    if (!lockSpotifyClient())
    {
      Serial.println(next ? "Failed to lock Spotify client for next track" : "Failed to lock Spotify client for previous track");
      return;
    }

    bool ok = next ? spotify_display->nextTrack() : spotify_display->previousTrack();
    if (playbackQueue != NULL)
    {
      xQueueReset(playbackQueue);
    }
    unlockSpotifyClient();

    if (!ok)
    {
      Serial.println(next ? "Spotify nextTrack request failed" : "Spotify previousTrack request failed");
    }
    requestSpotifyUpdate();
  }

  // ---- Text truncation & tap-to-scroll (title, artist, album) ----
  enum ScrollPhase { SCROLL_IDLE, SCROLL_START_PAUSE, SCROLL_OUT, SCROLL_END_PAUSE, SCROLL_BACK };

  struct TextLine
  {
    String full;
    String fitted;
    int width = 0;
    bool overflows = false;
    int y = 0;
    int offset = 0;
    ScrollPhase phase = SCROLL_IDLE;
    unsigned long nextTime = 0;
  };

  static const int NUM_LINES = 3;
  TextLine lines[NUM_LINES];
  int textStartY = 150 + 30;
  int lineSpacing = 18;
  bool scrolling = false;

  const int scrollStep = 2;
  const unsigned long scrollFrameInterval = 30;
  const unsigned long scrollEndPause = 1000;
  unsigned long textTapCoolDownInterval = 500;

  int textViewWidth()
  {
    return screenWidth - 20;
  }

  String fitText(const String &text, int maxWidth, int font)
  {
    if (tft.textWidth(text, font) <= maxWidth)
    {
      return text;
    }

    String t = text;
    while (t.length() > 0 && tft.textWidth(t + "...", font) > maxWidth)
    {
      t.remove(t.length() - 1);
      while (t.length() > 0 && ((uint8_t)t[t.length() - 1] & 0xC0) == 0x80)
      {
        t.remove(t.length() - 1);
      }
      if (t.length() > 0 && ((uint8_t)t[t.length() - 1] & 0xC0) == 0xC0)
      {
        t.remove(t.length() - 1);
      }
    }
    t.trim();
    return t + "...";
  }

  void setLine(int i, const String &text, int maxWidth)
  {
    lines[i].full = text;
    lines[i].width = tft.textWidth(text, 2);
    lines[i].overflows = lines[i].width > maxWidth;
    lines[i].fitted = fitText(text, maxWidth, 2);
    lines[i].y = textStartY + i * lineSpacing;
    lines[i].offset = 0;
    lines[i].phase = SCROLL_IDLE;
  }

  void drawFittedLine(int i)
  {
    tft.drawCentreString(lines[i].fitted, screenCenterX, lines[i].y, 2);
  }

  void restoreLine(int i)
  {
    tft.fillRect(0, lines[i].y, screenWidth, lineSpacing, TFT_BLACK);
    drawFittedLine(i);
  }

  void drawLineFrame(int i)
  {
    textSprite.fillSprite(TFT_BLACK);
    textSprite.drawString(lines[i].full, -lines[i].offset, 0, 2);
    textSprite.pushSprite(10, lines[i].y);
  }

  void handleTextTap()
  {
    if (scrolling)
    {
      return;
    }

    bool anyOverflow = false;
    for (int i = 0; i < NUM_LINES; i++)
    {
      if (lines[i].overflows)
      {
        anyOverflow = true;
      }
    }
    if (!anyOverflow)
    {
      return;
    }

    startTextScroll();
  }

  void startTextScroll()
  {
    if (textSprite.createSprite(textViewWidth(), tft.fontHeight(2)) == nullptr)
    {
      Serial.println("Failed to allocate text sprite");
      return;
    }
    textSprite.setTextColor(TFT_WHITE, TFT_BLACK);

    scrolling = true;
    for (int i = 0; i < NUM_LINES; i++)
    {
      if (!lines[i].overflows)
      {
        continue;
      }

      lines[i].offset = 0;
      lines[i].phase = SCROLL_START_PAUSE;
      lines[i].nextTime = millis() + scrollEndPause;
      drawLineFrame(i);
    }
  }

  void stopTextScroll()
  {
    if (!scrolling)
    {
      return;
    }

    scrolling = false;
    textSprite.deleteSprite();
    for (int i = 0; i < NUM_LINES; i++)
    {
      lines[i].phase = SCROLL_IDLE;
    }
  }

  void updateTextScroll()
  {
    if (!scrolling)
    {
      return;
    }

    bool anyActive = false;
    unsigned long now = millis();

    for (int i = 0; i < NUM_LINES; i++)
    {
      TextLine &l = lines[i];
      if (l.phase == SCROLL_IDLE)
      {
        continue;
      }

      anyActive = true;
      if (now < l.nextTime)
      {
        continue;
      }

      int maxOffset = l.width - textViewWidth();

      switch (l.phase)
      {
      case SCROLL_START_PAUSE:
        l.phase = SCROLL_OUT;
        break;

      case SCROLL_OUT:
        l.offset += scrollStep;
        if (l.offset >= maxOffset)
        {
          l.offset = maxOffset;
          l.phase = SCROLL_END_PAUSE;
          l.nextTime = now + scrollEndPause;
        }
        else
        {
          l.nextTime = now + scrollFrameInterval;
        }
        drawLineFrame(i);
        break;

      case SCROLL_END_PAUSE:
        l.phase = SCROLL_BACK;
        break;

      case SCROLL_BACK:
        l.offset -= scrollStep;
        if (l.offset <= 0)
        {
          l.offset = 0;
          l.phase = SCROLL_IDLE;
          restoreLine(i);
        }
        else
        {
          l.nextTime = now + scrollFrameInterval;
          drawLineFrame(i);
        }
        break;

      default:
        break;
      }
    }

    if (!anyActive)
    {
      scrolling = false;
      textSprite.deleteSprite();
    }
  }

  int displayImageUsingFile(char *albumArtUrl)
  {

    // In this example I reuse the same filename
    // over and over, maybe saving the art using
    // the album URI as the name would be better
    // as you could save having to download them each
    // time, but this seems to work fine.
    if (SPIFFS.exists(ALBUM_ART) == true)
    {
      Serial.println("Removing existing image");
      SPIFFS.remove(ALBUM_ART);
    }

    fs::File f = SPIFFS.open(ALBUM_ART, "w+");
    if (!f)
    {
      Serial.println("file open failed");
      return -1;
    }

    // Lock Spotify client while downloading album art
    if (!lockSpotifyClient())
    {
      f.close();
      Serial.println("Failed to lock Spotify client for album art");
      return -3;
    }
#if !defined(ESP_ARDUINO_VERSION_MAJOR) || ESP_ARDUINO_VERSION_MAJOR < 3
    client.setCACert(spotify_image_server_cert);
#endif
    bool gotImage = spotify_display->getImage(albumArtUrl, &f);
#if !defined(ESP_ARDUINO_VERSION_MAJOR) || ESP_ARDUINO_VERSION_MAJOR < 3
    client.setCACert(spotify_server_cert);
#endif
    unlockSpotifyClient();

    // Make sure to close the file!
    f.close();

    if (gotImage)
    {
      return drawImagefromFile(ALBUM_ART);
    }
    else
    {
      return -2;
    }
  }

  int drawImagefromFile(const char *imageFileUri)
  {
    unsigned long lTime = millis();
    if (!jpeg.open((const char *)imageFileUri, myOpen, myClose, myRead, mySeek, JPEGDraw))
    {
      return 0;
    }
    jpeg.setPixelType(1);
    int imagePosition = screenCenterX - (imageWidth / 2);
    // decode will return 1 on sucess and 0 on a failure
    int decodeStatus = jpeg.decode(imagePosition, 0, JPEG_SCALE_HALF);
    jpeg.close();
    Serial.print("Time taken to decode and display Image (ms): ");
    Serial.println(millis() - lTime);

    return decodeStatus;
  }

  void drawTouchButtons(bool backStatus, bool forwardStatus)
  {

    int buttonCenterY = 75;
    int leftButtonCenterX = 40;
    int rightButtonCenterX = screenWidth - leftButtonCenterX;

    // Draw back Button
    tft.fillCircle(leftButtonCenterX, buttonCenterY, 16, TFT_BLACK);
    tft.drawCircle(leftButtonCenterX, buttonCenterY, 16, TFT_WHITE);
    if (backStatus)
    {
      tft.fillCircle(leftButtonCenterX, buttonCenterY, 15, TFT_GREEN);
    }
    else
    {
      tft.drawCircle(leftButtonCenterX, buttonCenterY, 15, TFT_WHITE);
    }

    tft.fillTriangle(leftButtonCenterX - 4, buttonCenterY, leftButtonCenterX + 6, buttonCenterY - 10, leftButtonCenterX + 6, buttonCenterY + 10, TFT_WHITE);
    tft.drawRect(leftButtonCenterX - 6, buttonCenterY - 10, 2, 20, TFT_WHITE);

    // Draw forward Button
    tft.fillCircle(rightButtonCenterX, buttonCenterY, 16, TFT_BLACK);
    tft.drawCircle(rightButtonCenterX, buttonCenterY, 16, TFT_WHITE);
    if (forwardStatus)
    {
      tft.fillCircle(rightButtonCenterX, buttonCenterY, 15, TFT_GREEN);
    }
    else
    {
      tft.drawCircle(rightButtonCenterX, buttonCenterY, 15, TFT_WHITE);
    }

    tft.fillTriangle(rightButtonCenterX + 4, buttonCenterY, rightButtonCenterX - 6, buttonCenterY - 10, rightButtonCenterX - 6, buttonCenterY + 10, TFT_WHITE);
    tft.drawRect(rightButtonCenterX + 6, buttonCenterY - 10, 2, 20, TFT_WHITE);
  }
};
