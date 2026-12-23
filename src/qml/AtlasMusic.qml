import QtQuick
import QtMultimedia

MediaPlayer {
    signal finished()
    signal failed(string message)
    audioOutput: AudioOutput { volume: 0.48 }
    onMediaStatusChanged: if (mediaStatus === MediaPlayer.EndOfMedia) finished()
    onErrorOccurred: (error, message) => failed(message)
}
