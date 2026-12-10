# MotionTracking MK-II Plus for AviUtl2

<table>
	<thead>
		<tr>
			<th style="text-align:center">English</th>
			<th style="text-align:center"><a href="README.ja.md">日本語</a></th>
		</tr>
	</thead>
</table>

AviUtl ExEdit2 object tracking (rubbish) plugin based on LKT/optical flow.

## System Requirements

- CPU with AVX2 support
- Windows 10 or later
- Environment where DirectX11.3 is available
- AviUtl ExEdit2 version 2.1.18b or later
- Tested with AviUtl ExEdit2 version 2.1.18b.

## Installation

Put the .aux2 file in the zip into `any directory you like from which AviUtl ExEdit2 loads general-purpose plugins`.
Create a new directory named `MotionTracking_model` in the same directory as `MotionTrackingMKIIPlusforAviUtl2.aux2`.

The installation succeeded if "MotionTracking MK-II Plus for AviUtl2" has been added to the `View` menu of AviUtl ExEdit2.

Additional steps are required to use DaSiamRPN, Nano, or Vit, which are machine-learning-based tracking algorithms. (This is because it is difficult to bundle the trained data.)

### For DaSiamRPN

From the URLs written as comments in the source code at [this URL](https://github.com/opencv/opencv/blob/4.x/samples/dnn/dasiamrpn_tracker.cpp), download

- dasiamrpn_model.onnx
- dasiamrpn_kernel_r1.onnx
- dasiamrpn_kernel_cls1.onnx

and put them `in the MotionTracking_model directory`.

### For Nano

From [this URL](https://github.com/HonglinChu/SiamTrackers/tree/18b7791360acb3f6d276d47376a6f1ed516f1628/NanoTrack/models/nanotrackv2), download

- nanotrack_backbone_sim.onnx
- nanotrack_head_sim.onnx

and put them `in the MotionTracking_model directory`.

### For Vit

From [this URL](https://github.com/opencv/opencv_extra/blob/4.x/testdata/dnn/onnx/models/vitTracker.onnx), download

- vitTracker.onnx

and put it `in the MotionTracking_model directory`.

## Pre-track

Performs preprocessing before analysis. It is available from the Pre-track button inside `▶ Legacy Flow` on the main window, or from the Pre-track button on the Edit Result window.

1. Pre-track: HSV Cvt
   Converts the RGB image into HSV and displays it as if it were an RGB image. It can also display only one of the HSV channels.

2. Pre-track: BGSubtraction  
   A feature intended to separate moving objects from the background. It can output the separated RGB image or a grayscale mask. Please note that setting the Range value too large may cause an out-of-memory problem.

## Help

### MotionTracking MK-II Plus

#### How to Use

1. Use Range to choose the target section. The choices are as follows.

- All: The entire timeline
- Selected Range: The selected range
- Selected Object: The range of the selected object

2. Confirm the range with Set. (If you do not press Set, it is set automatically when you press Edit Result.)
3. Open Edit Result.
4. When you have finished editing the results, close it with x.
5. Insert the results into the timeline with Insert Object.

##### Operating Edit Result

The buttons needed for operation are described below.

| Button                | Shortcut | Description                                                              |
| --------------------- | -------- | ------------------------------------------------------------------------ |
| `[`                   | Alt + ↓  | Set the current frame as the start point of the analysis range           |
| `[-`                  | None     | Reset the start point to the beginning                                   |
| `]-`                  | None     | Reset the end point to the end                                           |
| `]`                   | Alt + ↑  | Set the current frame as the end point of the analysis range             |
| `\|◀◀`                | None     | Go to the start point                                                    |
| `\|◀T`                | Alt + ←  | Go to the previous edge of a section that has results                    |
| `◀`                   | None     | Play backward. Press again to stop                                       |
| `◀\|`                 | Ctrl + ← | Go back 1 frame                                                          |
| `\|▶`                 | Ctrl + → | Go forward 1 frame                                                       |
| `▶`                   | Space    | Play forward. Press again to stop                                        |
| `T▶\|`                | Alt + →  | Go to the next edge of a section that has results                        |
| `▶▶\|`                | None     | Go to the end point                                                      |
| `->` / `<->` / `Loop` | None     | Switch the playback mode. Stop at the edge / bounce at the edge / repeat |
| `◀T`                  | `<`      | Analyze continuously toward the start point. Press again to stop         |
| `◀T\|`                | `:`      | Analyze the previous 1 frame                                             |
| `\|T▶`                | `;`      | Analyze the next 1 frame                                                 |
| `T▶`                  | `>`      | Analyze continuously toward the end point. Press again to stop           |
| `Result List`         | None     | Show the list of analysis results                                        |
| `Pre-track`           | None     | Show the Pre-track settings window                                       |

The operations without buttons are as follows.

| Operation          | Shortcut         | Description                                              |
| ------------------ | ---------------- | -------------------------------------------------------- |
| Move the rectangle | ← → ↑ ↓          | Move by 1 pixel. Hold Shift as well to move by 10 pixels |
| Delete             | Delete           | Delete the result                                        |
| Cut / Copy / Paste | Ctrl + X / C / V | Cut, copy, or paste the result                           |
| Undo               | Ctrl + Z         | Undo the last edit                                       |
| Redo               | Ctrl + Shift + Z | Redo the undone edit                                     |
| Cancel dragging    | Esc              | Revert the result being edited with the mouse            |

- Analysis can be run when the current frame has a successful result and you are within the analysis range. It stops when tracking fails or when it reaches the edge of the range.
- When Result List has the focus, ↑ ↓ select rows.

##### Operating Result List

Show it with the `Result List` button on the Edit Result window.
This window lists the analysis results frame by frame so that you can check them as numbers.

**Meaning of the columns**

| frame        | x                             | y                             | width                  | height                  |
| ------------ | ----------------------------- | ----------------------------- | ---------------------- | ----------------------- |
| Frame number | x coordinate of the rectangle | y coordinate of the rectangle | Width of the rectangle | Height of the rectangle |

For frames without a rectangle, all columns other than `frame` are blank.
Clicking a row makes Edit Result jump to that frame. Hold Shift or Ctrl to select multiple rows.

**Row colors**

| Color      | Meaning                                         |
| ---------- | ----------------------------------------------- |
| Yellow     | Start point and end point of the analysis range |
| Light blue | The row currently shown in Edit Result          |
| Green      | Analysis succeeded                              |
| Red        | Analysis failed                                 |
| White      | Not analyzed, or deleted                        |

Rows other than the yellow ones are shown in the Windows selection color when selected.

**Right-click menu**

| Item          | Button | Shortcut | Description                                                         |
| ------------- | ------ | -------- | ------------------------------------------------------------------- |
| Cut           | None   | Ctrl + X | Copy the results of the selected rows and delete them               |
| Copy          | None   | Ctrl + C | Copy the results of the selected rows                               |
| Paste         | None   | Ctrl + V | Paste the copied results                                            |
| Delete        | None   | Delete   | Delete the results of the selected rows                             |
| Set In Point  | `[`    | Alt + ↓  | Set the first selected row as the start point of the analysis range |
| Set Out Point | `]`    | Alt + ↑  | Set the last selected row as the end point of the analysis range    |

- `[`, `]` and their shortcuts use the frame currently shown in Edit Result, not the selected rows.
- If you copied only 1 row, it is pasted into all selected rows.
- If you copied multiple rows, they are pasted starting from the first selected row, in the same arrangement as the source.
- If you copy a row without a result and paste it, the result at the destination is deleted.
- Cut, Delete, and Paste can be undone with Ctrl + Z.

##### Legacy Flow

> [!IMPORTANT]
> This is the workflow used in the original MotionTracking MK-II Plus, and in MotionTracking MK-II Plus for AviUtl2 up to version r114_5.
> It is stored inside `▶ Legacy Flow`.
> The UX has changed significantly with the implementation of Edit Result and various other features.
> The conventional processing is also kept so that those who moved from the AviUtl version are not confused.

0. Select the range of frames you want to track.
1. Click the "Select Object" button and drag in the popup window to specify the object to be tracked. Close the popup window with x or F3.
2. Click the "Analyze" button and wait until the analysis finishes. To abort the analysis, click the x button.
3. Click the "View Result" button and check the result. If the result is good, enable the "Invert Position" option depending on your purpose, then click "Insert Object" to insert the object, or save an Object file. If it is not good, either edit the result with "Edit Result", or click "Clear Result" to delete the result and go back to step 0 or 1.

> [!NOTE]
> **How analysis data is handled between Legacy Flow and Edit Result**
>
> - You can use Select Object without pressing Set for Range first. Range is set to Selected Range by default, and the range is set automatically once you press Select Object and select the target.
> - The results of Analyze can be edited in Edit Result.
> - The results edited in Edit Result can be viewed with View Result.
> - The rectangle selected with Select Object is not reflected in Edit Result.
> - Even if you have drawn a rectangle on the first frame in Edit Result, it is not reflected in Select Object. Therefore, pressing the Analyze button shows "Nothing Selected".
> - Running Analyze overwrites what you edited in Edit Result.

#### Export Object File

A single-frame error between normal results is corrected automatically.
CJK filenames are also supported.
The `Type` options Update Selected Object and Create New from Selected Object are not supported.

#### Options

##### Dropdown Menu Options

###### Method

Specifies the algorithm used for analysis.

1. Multi Instance Learning
2. KCF
3. CSRT
4. DaSiamRPN
5. Nano
6. Vit

###### Hue

Specifies the hue of the rectangle displayed in Edit Result, Object Selection, and View Result.

##### Wnd Scale

Sets the display scale of the windows shown by Edit Result / Select Object / View Result. It can be specified in the range of 0.00 to 1.00. Moving the slider all the way to the right (--) disables it.
Because the window size is forcibly changed from outside, there is a bug where the trackbar in View Result becomes extremely small. Please be careful when using it with View Result.

##### Insert Object Options

- Type: The output type of the results
    1. Graphic
       Inserts a figure object.
    2. Sub-Filter
       Inserts a sub filter.
    3. Filter effect
       Inserts a filter effect (position).
    4. Update Selected Object
       Updates the selected object that has X and Y.
       Please note that any midpoints you have set will be overwritten.
       When the selected object is a video, the "座標" (Position) effect is added and X and Y are set there.
    5. Create New from Selected Object
       Looks up the information of the selected object that has X and Y, and applies the results to its duplicate.
- Invert Position: Whether to invert the coordinates of the tracking results
- Ignore Aspect Ratio: Whether to ignore the aspect ratio and output the size as a scale percentage
- Smooth (Savitzky–Golay filter)
  When checked, reduces jitter in the analysis results.
  The settings are in `▶ Smooth Settings`. Basically, the default setting `Medium` is fine.
  Window and Polyorder can be changed when `Custom` is selected.
    - Strength: Selects the filter strength from Weak / Medium / Strong / Custom. `Window > Polyorder` is a required condition, so an error occurs if it is not met.
    - Window: Specifies the number of data points used for the calculation. Can be chosen from `3, 5, 7, 9, 11`. If too large, fine features of the values are lost. If too small, noise is not removed sufficiently.
    - Polyorder: The degree of the polynomial used for approximation. Can be chosen from `2, 3, 4`. If too high, new noise may be produced by overfitting. If too low, the result is smoothed too much and may not be able to follow large movements.

### Pre-track:BGSubtraction

#### Common Parameters

- Range: How many frames before and after the current frame are used for analysis [30]
- Shadow: 1 = Enable shadow detection [0]

#### MOG2 Only

- NMix: Number of Gaussian components in the background model [5]
- BG%: Background ratio [70%]

#### KNN Only

- d2T: Threshold on the squared distance between a pixel and a sample, used to decide whether the pixel is close to that sample [400]

## Building From Source

Please see [HOWTOBUILD.md](.github/HOWTOBUILD.md).

## Bug Report

- [GitHub](https://github.com/nullruptr/MotionTracking_MK-II_Plus_for_AviUtl2)
