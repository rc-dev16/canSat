let stream = null;

const LOCAL_CAM_NOTE = "Local laptop webcam (not CanSat / satellite video)";

export async function initVideo() {
  const select = document.getElementById("camera-select");
  const status = document.getElementById("video-status");
  const startBtn = document.getElementById("btn-video-start");
  const stopBtn = document.getElementById("btn-video-stop");

  status.textContent = LOCAL_CAM_NOTE;

  try {
    const devices = await navigator.mediaDevices.enumerateDevices();
    const cams = devices.filter((d) => d.kind === "videoinput");
    select.innerHTML = "";
    if (!cams.length) {
      select.innerHTML = "<option>No camera found</option>";
      status.textContent = `${LOCAL_CAM_NOTE} — no devices found`;
    } else {
      for (const cam of cams) {
        const opt = document.createElement("option");
        opt.value = cam.deviceId;
        opt.textContent = cam.label || `Camera ${select.length + 1}`;
        select.appendChild(opt);
      }
      status.textContent = `${LOCAL_CAM_NOTE} — ready`;
    }
  } catch (err) {
    status.textContent = `${LOCAL_CAM_NOTE} — enum failed: ${err.message}`;
  }

  startBtn.addEventListener("click", async () => {
    await startVideo(select.value);
  });
  stopBtn.addEventListener("click", stopVideo);
}

export async function startVideo(deviceId) {
  const video = document.getElementById("video-stream");
  const status = document.getElementById("video-status");
  stopVideo();
  try {
    const constraints = {
      video: deviceId ? { deviceId: { exact: deviceId } } : true,
      audio: false,
    };
    stream = await navigator.mediaDevices.getUserMedia(constraints);
    video.srcObject = stream;
    status.textContent = `${LOCAL_CAM_NOTE} — streaming`;
  } catch (err) {
    status.textContent = `${LOCAL_CAM_NOTE} — error: ${err.message}`;
  }
}

export function stopVideo() {
  const video = document.getElementById("video-stream");
  const status = document.getElementById("video-status");
  if (stream) {
    for (const track of stream.getTracks()) track.stop();
    stream = null;
  }
  video.srcObject = null;
  if (status) status.textContent = `${LOCAL_CAM_NOTE} — idle`;
}
