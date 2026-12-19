// SPDX-License-Identifier: GPL-3.0-only
// Records the FM-1 over USB on a Mac, nothing dropped (ffmpeg's avfoundation input drops pieces):
//   swiftc -O tools/usb_record.swift -o build/usb_record && build/usb_record SECONDS FILE.wav
// (one "timestamp gap" is the stop itself)
import Foundation
import CoreAudio
import AudioToolbox
func devs() -> [AudioDeviceID] { var a = AudioObjectPropertyAddress(mSelector: kAudioHardwarePropertyDevices, mScope: kAudioObjectPropertyScopeGlobal, mElement: 0); var s: UInt32 = 0
  AudioObjectGetPropertyDataSize(AudioObjectID(kAudioObjectSystemObject), &a, 0, nil, &s); var d = [AudioDeviceID](repeating: 0, count: Int(s)/4)
  AudioObjectGetPropertyData(AudioObjectID(kAudioObjectSystemObject), &a, 0, nil, &s, &d); return d }
func str(_ d: AudioDeviceID, _ sel: AudioObjectPropertySelector) -> String { var a = AudioObjectPropertyAddress(mSelector: sel, mScope: kAudioObjectPropertyScopeGlobal, mElement: 0); var r: Unmanaged<CFString>? = nil; var s = UInt32(MemoryLayout<CFString?>.size)
  return AudioObjectGetPropertyData(d, &a, 0, nil, &s, &r) == 0 ? (r?.takeRetainedValue() as String? ?? "") : "" }
let secs = Double(CommandLine.arguments[1])!, path = CommandLine.arguments[2]
guard let dev = devs().first(where: { str($0, kAudioObjectPropertyName) == "orrery" }) else { print("no orrery"); exit(1) }
var data = Data(); var last = -1.0, lastN = 0.0, gaps = 0, lost = 0.0
var fmt = AudioStreamBasicDescription(mSampleRate: 44100, mFormatID: kAudioFormatLinearPCM, mFormatFlags: kLinearPCMFormatFlagIsSignedInteger | kLinearPCMFormatFlagIsPacked, mBytesPerPacket: 4, mFramesPerPacket: 1, mBytesPerFrame: 4, mChannelsPerFrame: 2, mBitsPerChannel: 16, mReserved: 0)
var q: AudioQueueRef?
let dq = DispatchQueue(label: "r")
AudioQueueNewInputWithDispatchQueue(&q, &fmt, 0, dq) { (q, b, ts, _, _) in
  let n = Double(b.pointee.mAudioDataByteSize) / 4; let t = ts.pointee.mSampleTime
  if last >= 0 && abs(t - last - lastN) > 1 { gaps += 1; lost += t - last - lastN }
  last = t; lastN = n; data.append(Data(bytes: b.pointee.mAudioData, count: Int(b.pointee.mAudioDataByteSize))); AudioQueueEnqueueBuffer(q, b, 0, nil) }
var uid = str(dev, kAudioDevicePropertyDeviceUID) as CFString
print("device:", AudioQueueSetProperty(q!, kAudioQueueProperty_CurrentDevice, &uid, UInt32(MemoryLayout<CFString>.size)))
for _ in 0..<8 { var b: AudioQueueBufferRef?; AudioQueueAllocateBuffer(q!, 4096, &b); AudioQueueEnqueueBuffer(q!, b!, 0, nil) }
print("start:", AudioQueueStart(q!, nil)); Thread.sleep(forTimeInterval: secs); AudioQueueStop(q!, true); dq.sync {}
var h = Data("RIFF".utf8); func u32(_ v: UInt32) { withUnsafeBytes(of: v.littleEndian) { h.append(contentsOf: $0) } }; func u16(_ v: UInt16) { withUnsafeBytes(of: v.littleEndian) { h.append(contentsOf: $0) } }
u32(UInt32(36+data.count)); h.append(Data("WAVEfmt ".utf8)); u32(16); u16(1); u16(2); u32(44100); u32(176400); u16(4); u16(16); h.append(Data("data".utf8)); u32(UInt32(data.count))
try! (h+data).write(to: URL(fileURLWithPath: path))
// blocks of 512 frames that end in silence while the block has sound: the device sent too little for a moment (a packet it
// missed), and the Mac filled up. The timestamps do not show it
var cut = 0, firstCut = -1.0
data.withUnsafeBytes { (b: UnsafeRawBufferPointer) in
    let v = b.bindMemory(to: Int16.self); let n = v.count / 2
    var blk = 0
    while blk + 512 <= n {
        var tail = 0, peak = 0
        while tail < 512 && abs(Int(v[2 * (blk + 511 - tail)])) <= 4 && abs(Int(v[2 * (blk + 511 - tail) + 1])) <= 4 { tail += 1 }
        if tail >= 8 && tail < 500 { for i in 0..<(512 - tail) { peak = max(peak, abs(Int(v[2 * (blk + i)]))) } }
        if peak > 200 { cut += 1; if firstCut < 0 { firstCut = Double(blk) / 44100 } }
        blk += 512
    }
}
print("frames", data.count/4, "seconds", Double(data.count)/176400, "timestamp gaps", gaps, "lost", lost, "blocks cut short", cut, cut > 0 ? "first at \(firstCut) s" : "")
