#import <Foundation/Foundation.h>
#import <ReplayKit/ReplayKit.h>
#import <AVFoundation/AVFoundation.h>
#import <UIKit/UIKit.h>
#include <string>
#include "native_capture.hpp"
namespace {
int state=0; // idle, starting, recording, exporting, saved, failed
bool stopPending=false;
std::string status;
NSURL* output=nil;
NSURL* intermediate=nil;
void fail(NSString* reason){
    state=5;status=reason.UTF8String ?: "Native capture failed";
}
void stopNative(){
    if(state==1){stopPending=true;return;}
    if(state!=2)return;
    state=3;status="Saving MP4...";
    if(@available(iOS 14.0, macOS 11.0,*)){
        [[RPScreenRecorder sharedRecorder] stopRecordingWithOutputURL:intermediate completionHandler:^(NSError* error){
            dispatch_async(dispatch_get_main_queue(), ^{
                if(error){fail(error.localizedDescription);return;}
                AVURLAsset* asset=[AVURLAsset URLAssetWithURL:intermediate options:nil];
                AVAssetExportSession* exportSession=[[AVAssetExportSession alloc] initWithAsset:asset presetName:AVAssetExportPresetHighestQuality];
                if(!exportSession || ![exportSession.supportedFileTypes containsObject:AVFileTypeMPEG4]){
                    fail(@"MP4 export unavailable; original MOV retained");return;
                }
                exportSession.outputURL=output;exportSession.outputFileType=AVFileTypeMPEG4;
                exportSession.shouldOptimizeForNetworkUse=YES;
                [exportSession exportAsynchronouslyWithCompletionHandler:^{
                    dispatch_async(dispatch_get_main_queue(), ^{
                        if(exportSession.status!=AVAssetExportSessionStatusCompleted){
                            [[NSFileManager defaultManager] removeItemAtURL:output error:nullptr];
                            fail(exportSession.error.localizedDescription ?: @"MP4 export failed; original MOV retained");return;
                        }
                        AVURLAsset* result=[AVURLAsset URLAssetWithURL:output options:nil];
                        bool hasAudio=[result tracksWithMediaType:AVMediaTypeAudio].count>0;
                        [[NSFileManager defaultManager] removeItemAtURL:intermediate error:nullptr];
                        state=4;status=hasAudio?"MP4 saved with game audio":"MP4 saved; no audio track was supplied by the system";
                    });
                }];
            });
        }];
    }else fail(@"Native export requires iOS 14 or newer");
}
}
extern "C" bool shrub_native_start(const char* path){
    if(state>=1 && state<=3)return false;
    if(@available(iOS 14.0, macOS 11.0,*)){
        RPScreenRecorder* recorder=[RPScreenRecorder sharedRecorder];
        if(!recorder.available || recorder.recording){fail(@"Screen recording unavailable or already active");return false;}
        NSString* name=[NSString stringWithUTF8String:path];
        if(!name){fail(@"Invalid output filename");return false;}
        output=[NSURL fileURLWithPath:name];
        intermediate=[NSURL fileURLWithPath:[name stringByAppendingString:@".capture.mov"]];
        if([[NSFileManager defaultManager] fileExistsAtPath:name] || [[NSFileManager defaultManager] fileExistsAtPath:intermediate.path]){
            fail(@"Choose a new recording filename");return false;
        }
        state=1;status="Allow recording when prompted";stopPending=false;
        recorder.microphoneEnabled=NO;
        [recorder startRecordingWithHandler:^(NSError* error){
            dispatch_async(dispatch_get_main_queue(), ^{
                if(error){fail(error.localizedDescription);return;}
                state=2;status="Recording screen and game audio";
                if(stopPending)stopNative();
            });
        }];
        return true;
    }
    fail(@"Native capture requires iOS 14 or newer");return false;
}
extern "C" void shrub_native_stop(){stopNative();}
extern "C" int shrub_native_state(){if(state==2 && ![RPScreenRecorder sharedRecorder].recording)fail(@"System recording was interrupted");return state;}
extern "C" const char* shrub_native_status(){return status.c_str();}

extern "C" bool shrub_native_export(const char* path){
    NSString* filename=path?[NSString stringWithUTF8String:path]:nil;
    if(!filename || ![[NSFileManager defaultManager] fileExistsAtPath:filename])return false;
    NSURL* source=[NSURL fileURLWithPath:filename];
    if(@available(iOS 14.0,*)){
        UIWindow* window=nil;
        for(UIScene* scene in UIApplication.sharedApplication.connectedScenes){
            if(scene.activationState!=UISceneActivationStateForegroundActive || ![scene isKindOfClass:[UIWindowScene class]])continue;
            for(UIWindow* candidate in ((UIWindowScene*)scene).windows)if(candidate.isKeyWindow){window=candidate;break;}
            if(window)break;
        }
        if(!window)window=UIApplication.sharedApplication.keyWindow;
        UIViewController* controller=window.rootViewController;
        while(controller.presentedViewController)controller=controller.presentedViewController;
        if(!controller || controller.isBeingDismissed || [controller isKindOfClass:[UIDocumentPickerViewController class]])return false;
        // Export the real, already-written file. The provider handles copying and naming.
        UIDocumentPickerViewController* picker=[[UIDocumentPickerViewController alloc] initForExportingURLs:@[source] asCopy:YES];
        picker.shouldShowFileExtensions=YES;
        picker.allowsMultipleSelection=NO;
        [controller presentViewController:picker animated:YES completion:nil];
        return true;
    }
    return false;
}
