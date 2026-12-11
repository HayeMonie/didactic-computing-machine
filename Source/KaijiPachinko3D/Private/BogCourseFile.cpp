#include "BogCourseFile.h"

#include "BogCourseEditorData.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#include "Windows/AllowWindowsPlatformTypes.h"
#include <commdlg.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace
{
constexpr int32 MaxBytes = 64 * 1024;
constexpr int32 FileVersion = 2;
const TCHAR* FormatName = TEXT("CrownSprintCourse");

bool Fail(FText& Error, const TCHAR* Reason)
{
    Error = FText::FromString(Reason);
    return false;
}

bool Number(const FJsonObject& Object, const TCHAR* Key, double& Out)
{
    const auto Field = Object.TryGetField(Key);
    return Field.IsValid() && Field->Type == EJson::Number && Field->TryGetNumber(Out) && FMath::IsFinite(Out);
}

bool HasValidNesting(const FString& Json)
{
    int32 Depth = 0;
    bool bString = false;
    bool bEscaped = false;
    for (TCHAR Character : Json)
    {
        if (bEscaped) bEscaped = false;
        else if (bString && Character == TEXT('\\')) bEscaped = true;
        else if (Character == TEXT('"')) bString = !bString;
        else if (!bString)
        {
            if ((Character == TEXT('{') || Character == TEXT('[')) && ++Depth > 8) return false;
            if ((Character == TEXT('}') || Character == TEXT(']')) && --Depth < 0) return false;
        }
    }
    return Depth == 0 && !bString;
}

bool ReadPart(const FJsonObject& Object, int32 Version, FBogCoursePart& Part)
{
    FString KindName;
    double Option = 0.;
    if (!Object.TryGetStringField(TEXT("kind"), KindName) || KindName.Len() > 40 ||
        !Number(Object, TEXT("x"), Part.Position.X) || !Number(Object, TEXT("y"), Part.Position.Y) ||
        !Number(Object, TEXT("angle"), Part.Angle) || !Number(Object, TEXT("size"), Part.Size) ||
        !Number(Object, TEXT("power"), Part.Power) || !Number(Object, TEXT("option"), Option)) return false;
    if (Version >= 2 && (!Number(Object, TEXT("depth"), Part.Depth) ||
        !Number(Object, TEXT("rotateX"), Part.RotateX) || !Number(Object, TEXT("rotateZ"), Part.RotateZ))) return false;

    const int64 Kind = StaticEnum<EBogCoursePart>()->GetValueByNameString(KindName);
    if (Kind < 0 || Kind >= int64(EBogCoursePart::Count) || Option < 0. || Option >= int32(EBogCandy::Count) ||
        Option != FMath::RoundToDouble(Option)) return false;
    Part.Kind = EBogCoursePart(Kind);
    Part.Option = int32(Option);
    return true;
}
}

bool BogCourseFile::ChoosePath(const void* ParentWindow, bool bSave, const FString& SuggestedName, FString& Path, FText& Error)
{
    Error = FText::GetEmpty();
#if PLATFORM_WINDOWS
    TArray<TCHAR> Buffer;
    Buffer.SetNumZeroed(32768);
    if (bSave)
    {
        const FString FileName = FPaths::MakeValidFileName(SuggestedName) + TEXT(".") + Extension;
        FCString::Strncpy(Buffer.GetData(), *FileName, Buffer.Num());
    }
    OPENFILENAMEW Dialog = {};
    Dialog.lStructSize = sizeof(Dialog);
    Dialog.hwndOwner = static_cast<HWND>(const_cast<void*>(ParentWindow));
    Dialog.lpstrFilter = TEXT("弹珠机关卡 (*.bogcourse)\0*.bogcourse\0\0");
    Dialog.nFilterIndex = 1;
    Dialog.lpstrFile = Buffer.GetData();
    Dialog.nMaxFile = Buffer.Num();
    Dialog.lpstrDefExt = Extension;
    Dialog.lpstrTitle = bSave ? TEXT("导出弹珠机关卡") : TEXT("导入弹珠机关卡");
    Dialog.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST |
        (bSave ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST | OFN_HIDEREADONLY);
    if ((bSave ? ::GetSaveFileNameW(&Dialog) : ::GetOpenFileNameW(&Dialog)) == 0)
    {
        if (::CommDlgExtendedError() != 0) return Fail(Error, TEXT("无法打开系统文件选择器。"));
        return false;
    }
    Path = Buffer.GetData();
    return true;
#else
    return Fail(Error, TEXT("此平台没有可用的关卡文件选择器。"));
#endif
}

bool BogCourseFile::Write(const FBogCustomCourse& Course, const FString& Path, FText& Error)
{
    if (!FPaths::GetExtension(Path).Equals(Extension, ESearchCase::IgnoreCase))
        return Fail(Error, TEXT("关卡文件扩展名应为 .bogcourse。"));
    if (!Course.IsValid()) return Fail(Error, TEXT("这台机器的尺寸或机关参数无效，无法导出。"));

    FString Json;
    const auto Writer = TJsonWriterFactory<>::Create(&Json);
    Writer->WriteObjectStart();
    Writer->WriteValue(TEXT("format"), FormatName);
    const bool bSpatial = Course.IsSpatial();
    Writer->WriteValue(TEXT("version"), bSpatial ? FileVersion : 1);
    Writer->WriteValue(TEXT("name"), Course.Name);
    Writer->WriteValue(TEXT("width"), Course.Dimensions.X);
    Writer->WriteValue(TEXT("height"), Course.Dimensions.Y);
    Writer->WriteArrayStart(TEXT("parts"));
    const auto* Enum = StaticEnum<EBogCoursePart>();
    for (const auto& Part : Course.Parts)
    {
        Writer->WriteObjectStart();
        Writer->WriteValue(TEXT("kind"), Enum->GetNameStringByValue(int64(Part.Kind)));
        Writer->WriteValue(TEXT("x"), Part.Position.X);
        Writer->WriteValue(TEXT("y"), Part.Position.Y);
        Writer->WriteValue(TEXT("angle"), Part.Angle);
        if (bSpatial)
        {
            Writer->WriteValue(TEXT("depth"), Part.Depth);
            Writer->WriteValue(TEXT("rotateX"), Part.RotateX);
            Writer->WriteValue(TEXT("rotateZ"), Part.RotateZ);
        }
        Writer->WriteValue(TEXT("size"), Part.Size);
        Writer->WriteValue(TEXT("power"), Part.Power);
        Writer->WriteValue(TEXT("option"), Part.Option);
        Writer->WriteObjectEnd();
    }
    Writer->WriteArrayEnd();
    Writer->WriteObjectEnd();
    if (!Writer->Close()) return Fail(Error, TEXT("无法生成关卡文件。"));

    const FString TempPath = FPaths::GetPath(Path) / (FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".tmp"));
    if (FFileHelper::SaveStringToFile(Json, *TempPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
    {
#if PLATFORM_WINDOWS
        if (::MoveFileExW(*TempPath, *Path, MOVEFILE_REPLACE_EXISTING)) return true;
#else
        if (IFileManager::Get().Move(*Path, *TempPath)) return true;
#endif
    }
    IFileManager::Get().Delete(*TempPath, false, false, true);
    return Fail(Error, TEXT("无法写入关卡文件，请检查目标文件夹的写入权限。"));
}

bool BogCourseFile::Read(const FString& Path, FBogCustomCourse& Course, FText& Error)
{
    if (!FPaths::GetExtension(Path).Equals(Extension, ESearchCase::IgnoreCase))
        return Fail(Error, TEXT("请选择 .bogcourse 关卡文件。"));
    TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*Path));
    if (!Reader) return Fail(Error, TEXT("无法读取所选关卡文件。"));
    if (Reader->TotalSize() <= 0 || Reader->TotalSize() > MaxBytes)
        return Fail(Error, TEXT("关卡文件大小无效。"));
    FString Json;
    if (!FFileHelper::LoadFileToString(Json, *Reader) || Reader->IsError())
        return Fail(Error, TEXT("无法读取所选关卡文件。"));
    Reader.Reset();

    TSharedPtr<FJsonObject> Root;
    if (!HasValidNesting(Json) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root.IsValid())
        return Fail(Error, TEXT("关卡文件内容损坏。"));
    FString Format;
    double Version = 0.;
    if (!Root->TryGetStringField(TEXT("format"), Format) || Format != FormatName || !Number(*Root, TEXT("version"), Version))
        return Fail(Error, TEXT("这个文件不是弹珠机工坊关卡。"));
    if (Version != 1 && Version != FileVersion) return Fail(Error, TEXT("这个关卡文件的版本暂不支持。"));

    FBogCustomCourse Result;
    const TArray<TSharedPtr<FJsonValue>>* Parts = nullptr;
    if (!Root->TryGetStringField(TEXT("name"), Result.Name) ||
        !Number(*Root, TEXT("width"), Result.Dimensions.X) || !Number(*Root, TEXT("height"), Result.Dimensions.Y) ||
        !Root->TryGetArrayField(TEXT("parts"), Parts) || Parts->Num() < 2 || Parts->Num() > BogCourse::MaxParts)
        return Fail(Error, TEXT("关卡文件缺少有效的机器数据。"));
    Result.Name.TrimStartAndEndInline();
    for (const auto& Value : *Parts)
    {
        const TSharedPtr<FJsonObject>* Object = nullptr;
        FBogCoursePart Part;
        if (!Value.IsValid() || !Value->TryGetObject(Object) || !Object || !Object->IsValid() || !ReadPart(**Object, int32(Version), Part))
            return Fail(Error, TEXT("关卡文件包含无法识别的机关。"));
        Result.Parts.Add(Part);
    }
    if (!Result.IsValid()) return Fail(Error, TEXT("关卡里的机器尺寸或机关参数无效。"));
    Course = MoveTemp(Result);
    return true;
}
