#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

SpotifyDisplay *sp_Display;

SpotifyArduino spotify(client, NULL, NULL);

struct PlaybackSnapshot
{
  int status;
  bool hasTrack;
  char trackUri[SPOTIFY_URI_CHAR_LENGTH];
  char trackName[SPOTIFY_NAME_CHAR_LENGTH];
  char albumUri[SPOTIFY_URI_CHAR_LENGTH];
  char albumName[SPOTIFY_NAME_CHAR_LENGTH];
  char artistNames[SPOTIFY_MAX_NUM_ARTISTS][SPOTIFY_NAME_CHAR_LENGTH];
  char artistUris[SPOTIFY_MAX_NUM_ARTISTS][SPOTIFY_URI_CHAR_LENGTH];
  int numArtists;
  int albumImageHeights[SPOTIFY_NUM_ALBUM_IMAGES];
  int albumImageWidths[SPOTIFY_NUM_ALBUM_IMAGES];
  char albumImageUrls[SPOTIFY_NUM_ALBUM_IMAGES][200];
  int numImages;
  bool isPlaying;
  long progressMs;
  long durationMs;
  SpotifyPlayingType currentlyPlayingType;
};

QueueHandle_t playbackQueue = NULL;
SemaphoreHandle_t spotifyClientMutex = NULL;
TaskHandle_t spotifyPollingTaskHandle = NULL;
PlaybackSnapshot spotifyPlaybackResponse;

bool albumArtChanged = false;
bool forceImageRefreshPending = false;
bool currentPlaybackIsPlaying = false;

long songStartMillis;
long songDuration;

char lastTrackUri[200];

// You might want to make this much smaller, so it will update responsively

unsigned long delayBetweenRequests = 5000;        // Time between requests (5 seconds)
unsigned long delayBetweenErrorRetries = 10000;   // Backoff when Spotify/network errors occur

unsigned long delayBetweenProgressUpdates = 200; // Progress bar refresh interval (0.2 seconds)
unsigned long progressDueTime = 0;               // time when request due
bool wasIdleLogged = false;

bool lockSpotifyClient(TickType_t timeoutTicks = pdMS_TO_TICKS(5000))
{
  return spotifyClientMutex != NULL && xSemaphoreTake(spotifyClientMutex, timeoutTicks) == pdTRUE;
}

void unlockSpotifyClient()
{
  xSemaphoreGive(spotifyClientMutex);
}

void requestSpotifyUpdate()
{
  if (spotifyPollingTaskHandle != NULL)
  {
    xTaskNotifyGive(spotifyPollingTaskHandle);
  }
}

void toggleSpotifyPlayback()
{
  if (!lockSpotifyClient())
  {
    Serial.println("Failed to lock Spotify client for playback toggle");
    return;
  }

  bool shouldPlay = !currentPlaybackIsPlaying;
  bool success = shouldPlay ? spotify.play() : spotify.pause();
  if (success && playbackQueue != NULL)
  {
    xQueueReset(playbackQueue);
  }
  unlockSpotifyClient();

  if (!success)
  {
    Serial.println("Spotify playback toggle failed");
    return;
  }

  currentPlaybackIsPlaying = shouldPlay;
  sp_Display->setPlaybackPaused(!shouldPlay);
  requestSpotifyUpdate();
}

void copySpotifyText(char *destination, size_t destinationSize, const char *source)
{
  if (source == NULL)
  {
    destination[0] = '\0';
    return;
  }

  snprintf(destination, destinationSize, "%s", source);
}

void spotifySetup(SpotifyDisplay *theDisplay, const char *clientId, const char *clientSecret)
{
  sp_Display = theDisplay;
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  client.useBuiltinCACertBundle();
#else
  client.setCACert(spotify_server_cert);
#endif
  spotify.lateInit(clientId, clientSecret);

  lastTrackUri[0] = '\0';
}

bool isSameTrack(const char *trackUri)
{

  return strcmp(lastTrackUri, trackUri) == 0;
}

void setTrackUri(const char *trackUri)
{
  strcpy(lastTrackUri, trackUri);
}

void spotifyRefreshToken(const char *refreshToken)
{
  spotify.setRefreshToken(refreshToken);

  // If you want to enable some extra debugging
  // uncomment the "#define SPOTIFY_DEBUG" in SpotifyArduino.h

  Serial.println("Refreshing Access Tokens");
  if (!spotify.refreshAccessToken())
  {
    Serial.println("Failed to get access tokens");
  }
}

void handleCurrentlyPlaying(CurrentlyPlaying currentlyPlaying)
{
  memset(&spotifyPlaybackResponse, 0, sizeof(spotifyPlaybackResponse));
  spotifyPlaybackResponse.isPlaying = currentlyPlaying.isPlaying;
  spotifyPlaybackResponse.hasTrack = currentlyPlaying.trackUri != NULL;
  if (!spotifyPlaybackResponse.hasTrack)
  {
    return;
  }

  copySpotifyText(spotifyPlaybackResponse.trackUri, sizeof(spotifyPlaybackResponse.trackUri), currentlyPlaying.trackUri);
  copySpotifyText(spotifyPlaybackResponse.trackName, sizeof(spotifyPlaybackResponse.trackName), currentlyPlaying.trackName);
  copySpotifyText(spotifyPlaybackResponse.albumUri, sizeof(spotifyPlaybackResponse.albumUri), currentlyPlaying.albumUri);
  copySpotifyText(spotifyPlaybackResponse.albumName, sizeof(spotifyPlaybackResponse.albumName), currentlyPlaying.albumName);

  spotifyPlaybackResponse.numArtists = currentlyPlaying.numArtists;
  if (spotifyPlaybackResponse.numArtists > SPOTIFY_MAX_NUM_ARTISTS)
  {
    spotifyPlaybackResponse.numArtists = SPOTIFY_MAX_NUM_ARTISTS;
  }
  for (int i = 0; i < spotifyPlaybackResponse.numArtists; i++)
  {
    copySpotifyText(spotifyPlaybackResponse.artistNames[i], sizeof(spotifyPlaybackResponse.artistNames[i]), currentlyPlaying.artists[i].artistName);
    copySpotifyText(spotifyPlaybackResponse.artistUris[i], sizeof(spotifyPlaybackResponse.artistUris[i]), currentlyPlaying.artists[i].artistUri);
  }

  spotifyPlaybackResponse.numImages = currentlyPlaying.numImages;
  if (spotifyPlaybackResponse.numImages > SPOTIFY_NUM_ALBUM_IMAGES)
  {
    spotifyPlaybackResponse.numImages = SPOTIFY_NUM_ALBUM_IMAGES;
  }
  for (int i = 0; i < spotifyPlaybackResponse.numImages; i++)
  {
    spotifyPlaybackResponse.albumImageHeights[i] = currentlyPlaying.albumImages[i].height;
    spotifyPlaybackResponse.albumImageWidths[i] = currentlyPlaying.albumImages[i].width;
    copySpotifyText(spotifyPlaybackResponse.albumImageUrls[i], sizeof(spotifyPlaybackResponse.albumImageUrls[i]), currentlyPlaying.albumImages[i].url);
  }

  spotifyPlaybackResponse.progressMs = currentlyPlaying.progressMs;
  spotifyPlaybackResponse.durationMs = currentlyPlaying.durationMs;
  spotifyPlaybackResponse.currentlyPlayingType = currentlyPlaying.currentlyPlayingType;
}

void spotifyPollingTask(void *parameter)
{
  for (;;)
  {
    unsigned long waitMs = delayBetweenRequests;

    if (WiFi.status() != WL_CONNECTED)
    {
      waitMs = delayBetweenErrorRetries;
    }
    else
    {
      int status = -1;
      if (!lockSpotifyClient())
      {
        Serial.println("Failed to lock Spotify client");
        waitMs = delayBetweenErrorRetries;
      }
      else
      {
        memset(&spotifyPlaybackResponse, 0, sizeof(spotifyPlaybackResponse));
        status = spotify.getCurrentlyPlaying(handleCurrentlyPlaying, SPOTIFY_MARKET);
        if (status == 200 || status == 204)
        {
          spotifyPlaybackResponse.status = status;
          if (xQueueOverwrite(playbackQueue, &spotifyPlaybackResponse) != pdPASS)
          {
            Serial.println("Failed to queue Spotify playback update");
          }
        }
        unlockSpotifyClient();
      }

      if (status != 200 && status != 204)
      {
        Serial.print("Spotify polling error: ");
        Serial.println(status);
        waitMs = delayBetweenErrorRetries;
      }
    }

    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(waitMs));
  }
}

bool startSpotifyPollingTask()
{
  spotifyClientMutex = xSemaphoreCreateMutex();
  playbackQueue = xQueueCreate(1, sizeof(PlaybackSnapshot));
  if (spotifyClientMutex == NULL || playbackQueue == NULL)
  {
    Serial.println("Failed to create Spotify task synchronization");
    if (playbackQueue != NULL)
    {
      vQueueDelete(playbackQueue);
      playbackQueue = NULL;
    }
    if (spotifyClientMutex != NULL)
    {
      vSemaphoreDelete(spotifyClientMutex);
      spotifyClientMutex = NULL;
    }
    return false;
  }

  BaseType_t taskCreated = xTaskCreate(spotifyPollingTask, "spotify-poll", 12288, NULL, 1, &spotifyPollingTaskHandle);
  if (taskCreated != pdPASS)
  {
    Serial.println("Failed to create Spotify polling task");
    vQueueDelete(playbackQueue);
    vSemaphoreDelete(spotifyClientMutex);
    playbackQueue = NULL;
    spotifyClientMutex = NULL;
    return false;
  }

  return true;
}

void displayPlaybackSnapshot(const PlaybackSnapshot &snapshot)
{
  if (snapshot.status == 204)
  {
    currentPlaybackIsPlaying = false;
    songStartMillis = 0;
    sp_Display->setPlaybackPaused(true);
    if (!wasIdleLogged)
    {
      Serial.println("Doesn't seem to be anything playing");
      wasIdleLogged = true;
    }
    return;
  }

  if (snapshot.status != 200)
  {
    return;
  }

  wasIdleLogged = false;
  currentPlaybackIsPlaying = snapshot.isPlaying;
  if (!snapshot.hasTrack)
  {
    return;
  }

  CurrentlyPlaying currentlyPlaying = {};
  currentlyPlaying.trackUri = snapshot.trackUri;
  currentlyPlaying.trackName = snapshot.trackName;
  currentlyPlaying.albumUri = snapshot.albumUri;
  currentlyPlaying.albumName = snapshot.albumName;
  currentlyPlaying.numArtists = snapshot.numArtists;
  for (int i = 0; i < snapshot.numArtists; i++)
  {
    currentlyPlaying.artists[i].artistName = snapshot.artistNames[i];
    currentlyPlaying.artists[i].artistUri = snapshot.artistUris[i];
  }
  currentlyPlaying.numImages = snapshot.numImages;
  for (int i = 0; i < snapshot.numImages; i++)
  {
    currentlyPlaying.albumImages[i].height = snapshot.albumImageHeights[i];
    currentlyPlaying.albumImages[i].width = snapshot.albumImageWidths[i];
    currentlyPlaying.albumImages[i].url = snapshot.albumImageUrls[i];
  }
  currentlyPlaying.isPlaying = snapshot.isPlaying;
  currentlyPlaying.progressMs = snapshot.progressMs;
  currentlyPlaying.durationMs = snapshot.durationMs;
  currentlyPlaying.currentlyPlayingType = snapshot.currentlyPlayingType;

  bool trackChanged = !isSameTrack(currentlyPlaying.trackUri);
  if (trackChanged)
  {
    setTrackUri(currentlyPlaying.trackUri);
    sp_Display->printCurrentlyPlayingToScreen(currentlyPlaying);
  }

  albumArtChanged = sp_Display->processImageInfo(currentlyPlaying);

  if (currentlyPlaying.isPlaying)
  {
    long expectedStart = (long)millis() - currentlyPlaying.progressMs;
    long drift = songStartMillis == 0 ? 0 : labs(expectedStart - songStartMillis);
    if (trackChanged || songStartMillis == 0 || drift > 1500)
    {
      songStartMillis = expectedStart;
      sp_Display->displayTrackProgress(currentlyPlaying.progressMs, currentlyPlaying.durationMs);
    }
    songDuration = currentlyPlaying.durationMs;
  }
  else
  {
    songStartMillis = 0;
    songDuration = currentlyPlaying.durationMs;
    sp_Display->displayTrackProgress(currentlyPlaying.progressMs, currentlyPlaying.durationMs);
  }

  if (albumArtChanged || forceImageRefreshPending)
  {
    sp_Display->clearImage();
    if (sp_Display->getAlbumArtUrl()[0] == '\0')
    {
      albumArtChanged = false;
      forceImageRefreshPending = false;
    }
    else
    {
      int displayImageResult = sp_Display->displayImage();
      if (displayImageResult == 1)
      {
        albumArtChanged = false;
        forceImageRefreshPending = false;
      }
      else
      {
        Serial.print("failed to display image: ");
        Serial.println(displayImageResult);
      }
    }
  }

  sp_Display->setPlaybackPaused(!currentPlaybackIsPlaying);
}

void updateProgressBar()
{
  if (currentPlaybackIsPlaying && songStartMillis != 0 && songDuration > 0 &&
      (long)(millis() - progressDueTime) >= 0)
  {
    long songProgress = (long)millis() - songStartMillis;
    if (songProgress > songDuration)
    {
      songProgress = songDuration;
    }
    sp_Display->displayTrackProgress(songProgress, songDuration);
    progressDueTime = millis() + delayBetweenProgressUpdates;
  }
}

void updateCurrentlyPlaying(boolean forceUpdate)
{
  if (forceUpdate)
  {
    Serial.println("Forcing Spotify update");
    forceImageRefreshPending = true;
    requestSpotifyUpdate();
  }

  PlaybackSnapshot snapshot;
  if (playbackQueue != NULL && xQueueReceive(playbackQueue, &snapshot, 0) == pdTRUE)
  {
    displayPlaybackSnapshot(snapshot);
  }
}
