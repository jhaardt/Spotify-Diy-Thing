#include "spotifyDisplay.h"

#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>
// This is the library for interfacing with the display

// Can be installed from the library manager (Search for "ESP32 MATRIX DMA")
// https://github.com/mrfaptastic/ESP32-HUB75-MatrixPanel-I2S-DMA

#include <JPEGDEC.h>
// Library for decoding Jpegs from the API responses
//
// Can be installed from the library manager (Search for "JPEGDEC")
// https://github.com/bitbank2/JPEGDEC

// ----------------------------
// Dependency Libraries - each one of these will need to be installed.
// ----------------------------

// Adafruit GFX library is a dependency for the matrix Library
// Can be installed from the library manager
// https://github.com/adafruit/Adafruit-GFX-Library

// -------------------------------------
// -------   Matrix Config   ------
// -------------------------------------

const int panelResX = 64;      // Number of pixels wide of each INDIVIDUAL panel module.
const int panelResY = 64;     // Number of pixels tall of each INDIVIDUAL panel module.
const int panel_chain = 1;      // Total number of panels chained one to another

// -------------------------------
// Putting this stuff outside the class because
// I can't easily pass member functions in as callbacks for jpegdec

// -------------------------------

MatrixPanel_I2S_DMA *dma_display = nullptr;

uint16_t myBLACK = dma_display->color565(0, 0, 0);
uint16_t myWHITE = dma_display->color565(255, 255, 255);
uint16_t myRED = dma_display->color565(255, 0, 0);
uint16_t myGREEN = dma_display->color565(0, 255, 0);
uint16_t myBLUE = dma_display->color565(0, 0, 255);

JPEGDEC jpeg;

// This next function will be called during decoding of the jpeg file to
// render each block to the Matrix.  If you use a different display
// you will need to adapt this function to suit.
int JPEGDraw(JPEGDRAW *pDraw)
{
  // Stop further decoding as image is running off bottom of screen
  if (  pDraw->y >= dma_display->height() ) return 1;

  pauseOverlayBackup.capture(pDraw->x, pDraw->y, pDraw->iWidth, pDraw->iHeight, pDraw->pPixels);
  dma_display->drawRGBBitmap(pDraw->x, pDraw->y, pDraw->pPixels, pDraw->iWidth, pDraw->iHeight);
  return 1;
}

fs::File myfile;

void * myOpen(const char *filename, int32_t *size) {
  myfile = SPIFFS.open(filename);
  if (!myfile) {
    *size = 0;
    return nullptr;
  }
  *size = myfile.size();
  return &myfile;
}
void myClose(void *handle) {
  if (myfile) myfile.close();
}
int32_t myRead(JPEGFILE *handle, uint8_t *buffer, int32_t length) {
  if (!myfile) return 0;
  return myfile.read(buffer, length);
}
int32_t mySeek(JPEGFILE *handle, int32_t position) {
  if (!myfile) return 0;
  return myfile.seek(position);
}

class MatrixDisplay: public SpotifyDisplay {
  public:

    void displaySetup(SpotifyArduino *spotifyObj) {

      spotify_display = spotifyObj;

      Serial.println("matrix display setup");
      setWidth(panelResX * panel_chain);
      setHeight(panelResY);

      setImageHeight(64);
      setImageWidth(64);

      HUB75_I2S_CFG mxconfig(
        panelResX,   // module width
        panelResY,   // module height
        panel_chain    // Chain length
      );

      // If you are using a 64x64 matrix you need to pass a value for the E pin
      // The trinity connects GPIO 18 to E.
      // This can be commented out for any smaller displays (but should work fine with it)
      mxconfig.gpio.e = 18;

      // May or may not be needed depending on your matrix
      // Example of what needing it looks like:
      // https://github.com/mrfaptastic/ESP32-HUB75-MatrixPanel-I2S-DMA/issues/134#issuecomment-866367216
      mxconfig.clkphase = false;

      // Some matrix panels use different ICs for driving them and some of them have strange quirks.
      // If the display is not working right, try this.
      //mxconfig.driver = HUB75_I2S_CFG::FM6126A;

      dma_display = new MatrixPanel_I2S_DMA(mxconfig);
      dma_display->begin();
    }

    void showDefaultScreen() {
      dma_display->fillScreen(myBLACK);
    }

    void displayTrackProgress(long progress, long duration) {
      //Nothing to do for Matrix
    }

    void printCurrentlyPlayingToScreen(CurrentlyPlaying currentlyPlaying) {
      //Nothing to do for Matrix
    }

    void checkForInput() {
      //Nothing to do for Matrix
    }

    //Image Related
    void clearImage() {
      dma_display->fillScreen(myBLACK);
      playbackPausedOverlayVisible = false;
      albumDisplayed = false;
      pauseOverlayBackup.invalidate();
    }

    boolean processImageInfo(CurrentlyPlaying currentlyPlaying) {
      SpotifyImage selectedImage;
      if (!selectAlbumImage(currentlyPlaying, currentlyPlaying.numImages - 1, selectedImage)) {
        return clearAlbumArtInfo();
      }

      if (!albumDisplayed || !isSameAlbum(selectedImage.url)) {
        albumDisplayed = false;
        if (setAlbumArtUrl(selectedImage.url)) {
          setImageHeight(selectedImage.height > 0 ? selectedImage.height : panelResY);
          setImageWidth(selectedImage.width > 0 ? selectedImage.width : panelResX);
          return true;
        }

        return clearAlbumArtInfo();
      }

      return false;
    }

    int displayImage() {
      if (getAlbumArtUrl()[0] == '\0') {
        return 0;
      }

      int imageStatus = drawImagefromFile(ALBUM_ART);
      if (imageStatus == 1) {
        albumDisplayed = true;
        playbackPausedOverlayVisible = false;
        return imageStatus;
      }

      return imageStatus;
    }

    void setPlaybackPaused(bool paused) {
      if (!albumDisplayed || getAlbumArtUrl()[0] == '\0' || paused == playbackPausedOverlayVisible) {
        return;
      }

      int iconX, iconY, iconSize;
      pauseIconRect(iconX, iconY, iconSize);

      if (!paused) {
        // Put back the album-art pixels saved while decoding: instant
        if (pauseOverlayBackup.valid() && pauseOverlayBackup.x == iconX && pauseOverlayBackup.y == iconY &&
            pauseOverlayBackup.w == iconSize && pauseOverlayBackup.h == iconSize) {
          dma_display->drawRGBBitmap(iconX, iconY, pauseOverlayBackup.pixels, iconSize, iconSize);
          playbackPausedOverlayVisible = false;
        } else if (drawImagefromFile(ALBUM_ART) == 1) {
          playbackPausedOverlayVisible = false;
        }
        return;
      }

      uint16_t black = dma_display->color565(0, 0, 0);
      uint16_t white = dma_display->color565(255, 255, 255);
      dma_display->fillRoundRect(iconX, iconY, iconSize, iconSize, 5, black);

      int centerX = iconX + iconSize / 2;
      int centerY = iconY + iconSize / 2;
      int barWidth = max(2, iconSize / 6);
      int barHeight = iconSize / 2;
      int barY = centerY - barHeight / 2;
      dma_display->fillRect(centerX - barWidth - 2, barY, barWidth, barHeight, white);
      dma_display->fillRect(centerX + 2, barY, barWidth, barHeight, white);
      playbackPausedOverlayVisible = true;
    }

    void drawWifiManagerMessage(WiFiManager *myWiFiManager) {
      Serial.println("Entered Conf Mode");
      dma_display->fillScreen(myBLACK);
      dma_display->setTextSize(1);     // size 1 == 8 pixels high
      dma_display->setTextWrap(false);
      dma_display->setTextColor(myBLUE);
      dma_display->setCursor(0, 0);
      dma_display->print(myWiFiManager->getConfigPortalSSID());

      dma_display->setTextWrap(true);
      dma_display->setTextColor(myRED);
      dma_display->setCursor(0, 8);
      dma_display->print(WiFi.softAPIP());
    }

    void drawRefreshTokenMessage() {
      Serial.println("Refresh Token Mode");
      Serial.println("Entered Conf Mode");
      dma_display->fillScreen(myBLACK);
      dma_display->setTextSize(1);     // size 1 == 8 pixels high
      dma_display->setTextWrap(false);
      dma_display->setTextColor(myBLUE);
      dma_display->setCursor(0, 0);
      dma_display->print("Refresh Token");

      dma_display->setTextWrap(true);
      dma_display->setTextColor(myRED);
      dma_display->setCursor(0, 8);
      dma_display->print(WiFi.localIP());

    }

  private:

    void pauseIconRect(int &x, int &y, int &size) {
      size = constrain(min(imageWidth, imageHeight) / 2, 12, 32);
      x = imageWidth / 2 - size / 2;
      y = imageHeight / 2 - size / 2;
    }

    int drawImagefromFile(const char *imageFileUri) {
      unsigned long lTime = millis();
      if (!jpeg.open((const char *) imageFileUri, myOpen, myClose, myRead, mySeek, JPEGDraw)) {
        return 0;
      }
      int iconX, iconY, iconSize;
      pauseIconRect(iconX, iconY, iconSize);
      pauseOverlayBackup.begin(iconX, iconY, iconSize, iconSize);
      int decodeStatus = jpeg.decode(0, 0, 0);
      jpeg.close();
      Serial.print("Time taken to decode and display Image (ms): ");
      Serial.println(millis() - lTime);

      return decodeStatus;
    }

};
