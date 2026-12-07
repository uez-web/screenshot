#pragma once

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <iterator>
#include <string_view>

namespace app_language {
enum class Language : DWORD { English, Chinese };
inline std::atomic<Language> current{Language::English};
inline constexpr wchar_t valueName[] = L"InterfaceLanguage";

inline Language selected() { return current.load(std::memory_order_relaxed); }
inline bool isChinese() { return selected() == Language::Chinese; }

inline void load(const wchar_t *path) {
    DWORD value{}, bytes = sizeof(value);
    const bool english = RegGetValueW(HKEY_CURRENT_USER, path, valueName, RRF_RT_REG_DWORD,
                                      nullptr, &value, &bytes) == ERROR_SUCCESS &&
                         value == DWORD(Language::English);
    current.store(english ? Language::English : Language::Chinese, std::memory_order_relaxed);
}

inline bool save(const wchar_t *path, Language language) {
    const DWORD value = DWORD(language);
    if (RegSetKeyValueW(HKEY_CURRENT_USER, path, valueName, REG_DWORD, &value, sizeof(value)) != ERROR_SUCCESS)
        return false;
    current.store(language, std::memory_order_relaxed);
    return true;
}

struct Phrase {
    std::wstring_view english;
    const wchar_t *chinese;
};

inline constexpr Phrase phrases[] = {
    {L" (Unavailable)", L"（不可用）"},
    {L" shortcut is unavailable. Try another combination.", L" 快捷键不可用，请尝试其他组合。"},
    {L", Off", L"，已关闭"},
    {L", On", L"，已开启"},
    {L"Arrow", L"箭头"},
    {L"Cancel", L"取消"},
    {L"Capture", L"截图"},
    {L"Capture History", L"截图历史"},
    {L"Capture setting updated.", L"截图设置已更新。"},
    {L"Capture the screen or import an image to get started", L"截图或导入图片以开始编辑"},
    {L"Change", L"更改"},
    {L"Chinese → English", L"中译英"},
    {L"Choose the default screenshot folder", L"选择默认截图文件夹"},
    {L"Clear all edits", L"清除所有编辑"},
    {L"Click Save to apply the default shortcuts.", L"点击「保存」以应用默认快捷键。"},
    {L"Close", L"关闭"},
    {L"Close panel", L"关闭面板"},
    {L"Collapse", L"收起"},
    {L"Collapse screenshots", L"收起截图"},
    {L"Color", L"颜色"},
    {L"Copy", L"复制"},
    {L"Copy and finish", L"复制并完成"},
    {L"Copy text", L"复制文字"},
    {L"Could not capture the desktop.", L"无法截取桌面。"},
    {L"Could not copy text. Try again.", L"无法复制文字，请重试。"},
    {L"Could not copy the screenshot. Try again.", L"无法复制截图，请重试。"},
    {L"Could not create a scrolling capture.", L"无法创建滚动截图。"},
    {L"Could not create the Workbench panels.", L"无法创建工作台面板。"},
    {L"Could not create the edited screenshot.", L"无法生成编辑后的截图。"},
    {L"Could not create the mosaic preview.", L"无法创建马赛克预览。"},
    {L"Could not create the tray icon.", L"无法创建托盘图标。"},
    {L"Could not crop the image.", L"无法裁剪图片。"},
    {L"Could not delete this screenshot.", L"无法删除这张截图。"},
    {L"Could not drag the screenshot. Try again.", L"无法拖出截图，请重试。"},
    {L"Could not get recognition results.", L"未能获取识别结果。"},
    {L"Could not open the capture in the Workbench.", L"无法在工作台中打开截图。"},
    {L"Could not open the capture preview.", L"无法打开截图预览。"},
    {L"Could not open this image, or its dimensions are unsupported.", L"无法打开此图片，或图片尺寸超出支持范围。"},
    {L"Could not open this screenshot.", L"无法打开这张截图。"},
    {L"Could not process the text.", L"无法处理文字。"},
    {L"Could not read the desktop.", L"无法读取桌面画面。"},
    {L"Could not read the first frame of the scrolling capture.", L"无法读取滚动截图的第一帧。"},
    {L"Could not read the recognized text.", L"无法读取识别到的文字。"},
    {L"Could not read the selection.", L"无法读取所选区域。"},
    {L"Could not read the selection. Capture it again.", L"无法读取所选区域，请重新截图。"},
    {L"Could not read this screenshot.", L"无法读取这张截图。"},
    {L"Could not rotate the image.", L"无法旋转图片。"},
    {L"Could not save shortcuts. The previous shortcuts are still active.", L"无法保存快捷键，原设置仍然有效。"},
    {L"Could not save the capture setting.", L"无法保存截图设置。"},
    {L"Could not save the image.", L"无法保存图片。"},
    {L"Could not save the language setting.", L"无法保存语言设置。"},
    {L"Could not save the screenshot to history.", L"无法将截图保存到历史记录。"},
    {L"Could not save the screenshot.", L"无法保存截图。"},
    {L"Could not save the screenshot. Try again.", L"无法保存截图，请重试。"},
    {L"Could not show scrolling capture controls. Select the area again.", L"无法显示滚动截图控件，请重新选择区域。"},
    {L"Could not start offline recognition.", L"无法启动离线识别。"},
    {L"Could not start scrolling capture. Select an area at least 24 × 32 pixels.", L"无法开始滚动截图，请选择至少 24 × 32 像素的区域。"},
    {L"Could not start text recognition.", L"无法开始文字识别。"},
    {L"Could not update startup. Check the application path and permissions.", L"无法更新开机自启，请检查应用路径和权限。"},
    {L"Crop", L"裁剪"},
    {L"Crop image", L"裁剪图片"},
    {L"Default screenshot folder", L"默认截图文件夹"},
    {L"Default screenshot folder updated.", L"默认截图文件夹已更新。"},
    {L"Done", L"完成"},
    {L"EN → ZH", L"英 → 中"},
    {L"Each capture action needs a different shortcut.", L"每项截图操作都需要使用不同的快捷键。"},
    {L"English → Chinese", L"英译中"},
    {L"Exit VeilShot", L"退出 VeilShot"},
    {L"Expand screenshots", L"展开截图"},
    {L"Export failed. Your selection is still available.", L"导出失败，仍保留所选区域。"},
    {L"Extract text", L"提取文字"},
    {L"Extracting text…", L"正在提取文字…"},
    {L"Filled rectangle", L"实心矩形"},
    {L"Freeform", L"自由比例"},
    {L"Freehand", L"画笔"},
    {L"Full-screen capture", L"全屏截图"},
    {L"Hide during capture", L"截图时隐藏应用"},
    {L"Highlighter", L"荧光笔"},
    {L"Image saved.", L"图片已保存。"},
    {L"Import image", L"导入图片"},
    {L"Insert text", L"插入文字"},
    {L"Keyboard Shortcuts", L"快捷键"},
    {L"Language", L"语言"},
    {L"Language updated.", L"语言已切换。"},
    {L"Launch at sign-in", L"开机自启"},
    {L"Line", L"直线"},
    {L"Maximize / Restore", L"最大化／还原"},
    {L"Minimize", L"最小化"},
    {L"Mosaic", L"马赛克"},
    {L"Move or resize the selection to leave room for the controls.", L"请移动或缩小选区，为操作栏留出空间。"},
    {L"Move selection", L"移动选框"},
    {L"No additional frames captured. Scroll down inside the selection.", L"未截取到新增内容，请在选区内向下滚动。"},
    {L"No screenshots yet", L"暂无截图"},
    {L"No text found.", L"未发现文字。"},
    {L"No text was detected in the selection.", L"选区内未检测到文字。"},
    {L"Not enough memory to export the selection.", L"内存不足，无法导出所选区域。"},
    {L"Offline recognition failed. Check the PP-OCRv6 Small models and runtime.", L"离线识别失败，请检查 PP-OCRv6 Small 模型及运行环境。"},
    {L"Outline ellipse", L"空心圆圈"},
    {L"Outline rectangle", L"空心矩形"},
    {L"Pan canvas", L"移动画布"},
    {L"Recognizing and translating text…", L"正在识别并翻译文字…"},
    {L"Recognizing text…", L"正在识别文字…"},
    {L"Rectangle (4:3)", L"矩形（4:3）"},
    {L"Redo (Ctrl+Y)", L"重做（Ctrl+Y）"},
    {L"Region capture", L"区域截图"},
    {L"Release to update the extracted text.", L"松开鼠标以更新提取的文字。"},
    {L"Release to update the translation.", L"松开鼠标以更新译文。"},
    {L"Reset defaults", L"恢复默认设置"},
    {L"Revert to Original", L"恢复原图"},
    {L"Rotate 90° clockwise", L"顺时针旋转 90°"},
    {L"Save", L"保存"},
    {L"Screenshot copied.", L"截图已复制。"},
    {L"Screenshot data is incomplete.", L"截图数据不完整。"},
    {L"Screenshot removed from history.", L"已从历史记录中删除截图。"},
    {L"Screenshot saved.", L"截图已保存。"},
    {L"Scrolling capture", L"滚动截图"},
    {L"Select an area at least 24 × 32 pixels.", L"请选择至少 24 × 32 像素的区域。"},
    {L"Settings…", L"设置…"},
    {L"Shortcuts saved.", L"快捷键已保存。"},
    {L"Size limit reached. The captured portion has been stitched.", L"已达到尺寸上限，已拼接截取到的内容。"},
    {L"Square", L"正方形"},
    {L"Start scrolling", L"开始滚动"},
    {L"Startup setting updated.", L"开机自启设置已更新。"},
    {L"Switch translation direction", L"切换翻译方向"},
    {L"System Settings", L"系统设置"},
    {L"Text copied.", L"文字已复制。"},
    {L"The PP-OCRv6 Small offline recognition package is incomplete.", L"PP-OCRv6 Small 离线识别组件不完整。"},
    {L"The desktop is larger than the supported size.", L"桌面尺寸超出支持范围。"},
    {L"The frames do not overlap. Return to the start and scroll down slowly.", L"画面没有重叠，请回到起始位置并缓慢向下滚动。"},
    {L"The offline model for this translation direction is not installed.", L"尚未安装此翻译方向的离线模型。"},
    {L"The pinned column is full. Close a pinned screenshot and try again.", L"置顶区域已满，请关闭一张置顶截图后重试。"},
    {L"The screenshot format or dimensions are invalid.", L"截图格式或尺寸无效。"},
    {L"The translation engine returned no usable text.", L"翻译引擎未返回可用的译文。"},
    {L"This folder cannot be used. Choose a writable folder.", L"无法使用此文件夹，请选择可写入的文件夹。"},
    {L"This image has unsaved changes. Continue?", L"此图片有未保存的更改，是否继续？"},
    {L"Translate text", L"翻译文字"},
    {L"Translation failed. Check the model for this language direction.", L"翻译失败，请检查此语言方向的模型。"},
    {L"Undo (Ctrl+Z)", L"撤销（Ctrl+Z）"},
    {L"VeilShot  ·  Drag to move / Double-click to capture", L"VeilShot  ·  拖动以移动／双击截图"},
    {L"VeilShot Options", L"VeilShot 选项"},
    {L"VeilShot Workbench", L"VeilShot 工作台"},
    {L"VeilShot tray menu", L"VeilShot 托盘菜单"},
    {L"VeilShot · Extract text", L"VeilShot · 提取文字"},
    {L"VeilShot · Offline Translation", L"VeilShot · 离线翻译"},
    {L"VeilShot · Screen Capture", L"VeilShot · 截图工具"},
    {L"VeilShot · Workbench", L"VeilShot · 工作台"},
    {L"Workbench", L"工作台"},
    {L"ZH → EN", L"中 → 英"},
};

inline const wchar_t *tr(const wchar_t *english) {
    if (!isChinese()) return english;
    const auto it = std::lower_bound(std::begin(phrases), std::end(phrases), std::wstring_view(english),
                                    [](const Phrase &phrase, std::wstring_view key) { return phrase.english < key; });
    return it != std::end(phrases) && it->english == english ? it->chinese : english;
}
}
