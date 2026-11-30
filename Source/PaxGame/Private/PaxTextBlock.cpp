#include "PaxTextBlock.h"

#include "Types/ISlateMetaData.h"
#include "UObject/GCObject.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
    /** Owned by Slate only: never references the UTextBlock or its widget tree. */
    class FPaxTextBrushMetadata final : public ISlateMetaData, public FGCObject
    {
    public:
        SLATE_METADATA_TYPE(FPaxTextBrushMetadata,ISlateMetaData)
        FSlateBrush Brush;
        virtual void AddReferencedObjects(FReferenceCollector& Collector) override
        {
            Brush.AddReferencedObjects(Collector);
        }
        virtual FString GetReferencerName() const override
        {
            return TEXT("FPaxTextBrushMetadata");
        }
    };
}

void UPaxTextBlock::PreserveSlateBrush()
{
    if(MyTextBlock.IsValid())
    {
        const TSharedRef<FPaxTextBrushMetadata> Metadata=MyTextBlock->FindOrAddMetaData<FPaxTextBrushMetadata>();
        Metadata->Brush=GetStrikeBrush();
        MyTextBlock->SetStrikeBrush(&Metadata->Brush);
    }
}

void UPaxTextBlock::SynchronizeProperties()
{
    Super::SynchronizeProperties();
    PreserveSlateBrush();
}

void UPaxTextBlock::ReleaseSlateResources(bool bReleaseChildren)
{
    // A base SetStrikeBrush call can have changed the value since synchronization.
    // Snapshot it before UMG releases the cached Slate pointer or GC frees this leaf.
    PreserveSlateBrush();
    Super::ReleaseSlateResources(bReleaseChildren);
}
