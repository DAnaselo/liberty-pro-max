#pragma once

#import <UIKit/UIKit.h>
#include "launcher_mobile_options.h"

namespace {
inline NSString* MobileCustomFpsTitle(NSUserDefaults* d) {
  return [NSString stringWithFormat:@"Custom (%d fps)", CustomFps(d)];
}

// Commit both settings together so Cancel keeps the previous frame limit.
inline void EditMobileFps(UIViewController* owner, NSUserDefaults* d, NSString* key, void (^refresh)(void)) {
  UIAlertController* alert = [UIAlertController alertControllerWithTitle:@"Custom frame limit"
      message:[NSString stringWithFormat:@"Enter a whole number from %d to %d FPS.",kCustomLimitMin,kCustomLimitMax] preferredStyle:UIAlertControllerStyleAlert];
  [alert addTextFieldWithConfigurationHandler:^(UITextField* field) {
    field.keyboardType = UIKeyboardTypeNumberPad;
    field.text = @(CustomFps(d)).stringValue;
    field.clearButtonMode = UITextFieldViewModeWhileEditing;
  }];
  UITextField* field = alert.textFields.firstObject;
  __weak UITextField* weakField = field;
  UIAlertAction* save = [UIAlertAction actionWithTitle:@"Save" style:UIAlertActionStyleDefault handler:^(UIAlertAction*) {
    NSInteger fps = ParseCustomLimit(field.text);
    if (!fps) return;
    [d setInteger:fps forKey:kCustomFpsKey];
    [d setInteger:kMobileCustomLimit forKey:key];
    refresh();
  }];
  __weak UIAlertAction* weakSave = save;
  [field addAction:[UIAction actionWithHandler:^(UIAction*) {
    weakSave.enabled = ParseCustomLimit(weakField.text) != 0;
  }] forControlEvents:UIControlEventEditingChanged];
  [alert addAction:[UIAlertAction actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:nil]];
  [alert addAction:save];
  [owner presentViewController:alert animated:YES completion:nil];
}
}
