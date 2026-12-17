import CoreAudio
import Foundation
// The real sample rates of the FM-1 and the Mac's speakers, by the Mac's clock, over SECONDS.
// swiftc -O tools/usb_rate.swift -o build/usb_rate && build/usb_rate 40
final class C{var s0=0.0,t0:UInt64=0,s1=0.0,t1:UInt64=0,n=0}
var tb=mach_timebase_info_data_t();mach_timebase_info(&tb)
func dev(_ want:String)->AudioObjectID{var a=AudioObjectPropertyAddress(mSelector:kAudioHardwarePropertyDevices,mScope:kAudioObjectPropertyScopeGlobal,mElement:0);var n:UInt32=0;AudioObjectGetPropertyDataSize(1,&a,0,nil,&n);var v=[AudioObjectID](repeating:0,count:Int(n)/4);AudioObjectGetPropertyData(1,&a,0,nil,&n,&v)
 for d in v{var b=AudioObjectPropertyAddress(mSelector:kAudioObjectPropertyName,mScope:kAudioObjectPropertyScopeGlobal,mElement:0);var s:Unmanaged<CFString>?;var m=UInt32(8);AudioObjectGetPropertyData(d,&b,0,nil,&m,&s);if (s?.takeRetainedValue() as String?)==want{return d}};return 0}
let names=["orrery","MacBook Pro Speakers"];var cs=[C]()
for (i,nm) in names.enumerated(){let c=C();cs.append(c);let d=dev(nm);var p:AudioDeviceIOProcID?
 let e=AudioDeviceCreateIOProcIDWithBlock(&p,d,nil){now,_,inT,out,outT in
  let buf=UnsafeMutableAudioBufferListPointer(out);for b in buf{if let m=b.mData{memset(m,0,Int(b.mDataByteSize))}}
  let t=i==0 ? inT.pointee:outT.pointee; if c.n==200{c.s0=t.mSampleTime;c.t0=t.mHostTime};if c.n>200{c.s1=t.mSampleTime;c.t1=t.mHostTime};c.n+=1}
 print(nm,"id",d,"open",e,"start",AudioDeviceStart(d,p))}
let secs=Double(CommandLine.arguments[1])!
Thread.sleep(forTimeInterval:secs)
var r=[Double]()
for (i,nm) in names.enumerated(){let c=cs[i];let dt=Double(c.t1-c.t0)*Double(tb.numer)/Double(tb.denom)/1e9;let f=(c.s1-c.s0)/dt;r.append(f);print(nm,"real rate",String(format:"%.3f",f),"off by ppm",String(format:"%.1f",(f/44100-1)*1e6))}
let d=r[0]-r[1];print("difference frames/s",String(format:"%.2f",d),"-> 1280 frames every",String(format:"%.1f",1280/abs(d)),"s")
