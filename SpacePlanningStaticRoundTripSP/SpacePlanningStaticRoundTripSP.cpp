#include <cstdio>
#include <vector>
#include <functional>
#include <sys/stat.h>
#include <Windows.h>
#include <FLImaging.h>
#include "../CommonHeader/ErrorPrint.h"

namespace SpacePlanning = FLImaging::ThreeDim::SpacePlanning;

// SpacePlanningStaticSP 고급 예제: top item 만 한 개씩 반대편 팔레트로 옮긴 뒤 다시 되돌립니다.
// Advanced SpacePlanningStaticSP example: move only top-pickable items to the other pallet and back.
// 모든 품목은 수평 회전을 허용하며, world Z축이 위를 향합니다.
// All items allow horizontal rotation; the world Z axis points upward.
// 상단 물품 집기 판정은 그리퍼의 수평 영역이 아이템 안에 들어오는 이 예제의 설정을 전제로 합니다.
// The top-item picking check assumes the gripper footprint stays inside each item, as configured here.

namespace
{
	// 배치된 물품 하나. flpMin/flpMax 는 회전 적용 후 영역 // Placed item; flpMin/flpMax store rotated bounds
	struct SItemInstance
	{
		int32_t i32ItemSpecIndex;
		SpacePlanning::SPlacementInfo placement;
		CFLPoint3<float> flpMin;
		CFLPoint3<float> flpMax;
	};

	// 이 예제의 팔레트는 world 축과 나란합니다. // The example pallets are aligned with the world axes.
	SItemInstance MakeItemInstance(const std::vector<SpacePlanning::SItemSpec>& vctItemSpecs, const SpacePlanning::SPlacementInfo& placement)
	{
		const SpacePlanning::SItemSpec& itemSpec = vctItemSpecs[placement.i32ItemIndex];
		const bool bRotated = placement.eRotation == SpacePlanning::EItemRotation_CounterClockwise90 || placement.eRotation == SpacePlanning::EItemRotation_Clockwise90;
		const float f32Width = bRotated ? itemSpec.f32Depth : itemSpec.f32Width;
		const float f32Depth = bRotated ? itemSpec.f32Width : itemSpec.f32Depth;
		float f32OffsetX = itemSpec.f32PivotOffsetX;
		float f32OffsetY = itemSpec.f32PivotOffsetY;

		switch(placement.eRotation)
		{
		case SpacePlanning::EItemRotation_CounterClockwise90:
			f32OffsetX = -itemSpec.f32PivotOffsetY;
			f32OffsetY = itemSpec.f32PivotOffsetX;
			break;
		case SpacePlanning::EItemRotation_CounterClockwise180:
			f32OffsetX = -itemSpec.f32PivotOffsetX;
			f32OffsetY = -itemSpec.f32PivotOffsetY;
			break;
		case SpacePlanning::EItemRotation_Clockwise90:
			f32OffsetX = itemSpec.f32PivotOffsetY;
			f32OffsetY = -itemSpec.f32PivotOffsetX;
			break;
		}

		SItemInstance instance;
		instance.i32ItemSpecIndex = placement.i32ItemIndex;
		instance.placement = placement;
		instance.flpMin = CFLPoint3<float>(placement.flpPosition.x - f32OffsetX - f32Width / 2,
			placement.flpPosition.y - f32OffsetY - f32Depth / 2, placement.flpPosition.z - itemSpec.f32Height);
		instance.flpMax = CFLPoint3<float>(instance.flpMin.x + f32Width,
			instance.flpMin.y + f32Depth, placement.flpPosition.z);
		return instance;
	}

	// lower 위에 upper 가 얹혀 있는지 판정 // Check whether upper rests on lower
	bool IsBelow(const SItemInstance& lower, const SItemInstance& upper)
	{
		const bool bXOverlap = (lower.flpMin.x < upper.flpMax.x) && (upper.flpMin.x < lower.flpMax.x);
		const bool bYOverlap = (lower.flpMin.y < upper.flpMax.y) && (upper.flpMin.y < lower.flpMax.y);
		const bool bUpperIsAbove = upper.flpMin.z >= lower.flpMax.z - 0.001f;

		return bXOverlap && bYOverlap && bUpperIsAbove;
	}

	// 한 팔레트의 배치 상태와 상단 물품 판정용 countAbove // Pallet placement state and countAbove for top-item checks
	struct SPalletState
	{
		std::vector<SItemInstance> vctItems;
		std::vector<int32_t> vctCountAbove;

		void Clear()
		{
			vctItems.clear();
			vctCountAbove.clear();
		}

		// 물품을 추가하고 아래 물품들의 countAbove 갱신 // Add an item and update countAbove of items below it
		void AddInstance(const SItemInstance& instance)
		{
			for(size_t i = 0; i < vctItems.size(); ++i)
			{
				if(IsBelow(vctItems[i], instance))
					vctCountAbove[i]++;
			}

			vctItems.push_back(instance);
			vctCountAbove.push_back(0);
		}

		// 지정 타입의 상단 물품을 제거하고 새로 드러난 상단 인덱스를 반환 // Remove one top item and return newly exposed tops
		CResult RemovePickableOfType(int32_t i32ItemSpecIndex, std::vector<int32_t>& vctNewlyPickable)
		{
			int32_t i32Found = -1;
			for(size_t j = 0; j < vctItems.size(); ++j)
			{
				if(vctItems[j].i32ItemSpecIndex == i32ItemSpecIndex && vctCountAbove[j] == 0)
				{
					i32Found = static_cast<int32_t>(j);
					break;
				}
			}

			if(i32Found < 0)
				return EResult_DoesNotExist;

			const SItemInstance removed = vctItems[i32Found];
			vctItems.erase(vctItems.begin() + i32Found);
			vctCountAbove.erase(vctCountAbove.begin() + i32Found);

			for(size_t i = 0; i < vctItems.size(); ++i)
			{
				if(IsBelow(vctItems[i], removed))
				{
					const int32_t i32Old = vctCountAbove[i];
					vctCountAbove[i]--;

					if(i32Old == 1)
						vctNewlyPickable.push_back(static_cast<int32_t>(i));
				}
			}

			return EResult_OK;
		}
	};

	// 실행 파일 경로 // Executable path used as the cache reference
	CFLString<wchar_t> GetExecutablePath()
	{
		wchar_t wcsPath[MAX_PATH];
		wcsPath[0] = L'\0';
		GetModuleFileNameW(NULL, wcsPath, MAX_PATH);
		return CFLString<wchar_t>(wcsPath);
	}

	// 캐시가 기준 파일보다 최신인지 확인 // Check whether the cache is newer than the reference file
	bool IsCacheUpToDate(const CFLString<wchar_t>& flsCache, const CFLString<wchar_t>& flsReference)
	{
		struct _stat64 stCache;
		if(_wstat64(flsCache.GetString(), &stCache) != 0)
			return false;

		struct _stat64 stReference;
		if(_wstat64(flsReference.GetString(), &stReference) != 0)
			return false;

		return stCache.st_mtime > stReference.st_mtime;
	}

	// 동일 사양으로 알고리즘 구성 및 학습 // Configure and learn with identical specs
	CResult ConfigureAndLearn(CSpacePlanningStaticSP& spacePlanningStaticSP, const CFLPoint3<float>& flpPalletSize, float f32WorldXOffset,
	                          const std::vector<SpacePlanning::SItemSpec>& vctItemSpecs, const std::vector<int32_t>& vctItemCounts)
	{
		CResult res = EResult_UnknownError;

		do
		{
			// 재학습 시 사양 중복 추가 방지 // Avoid duplicated specs on re-learn
			spacePlanningStaticSP.Clear();

			if((res = spacePlanningStaticSP.SetCalibrationPoint(SpacePlanning::ECalibrationCorner_LeftNear, CFLPoint3<float>(f32WorldXOffset, 0.f, 0.f))).IsFail() ||
			   (res = spacePlanningStaticSP.SetCalibrationPoint(SpacePlanning::ECalibrationCorner_RightNear, CFLPoint3<float>(f32WorldXOffset + flpPalletSize.x, 0.f, 0.f))).IsFail() ||
			   (res = spacePlanningStaticSP.SetCalibrationPoint(SpacePlanning::ECalibrationCorner_RightFar, CFLPoint3<float>(f32WorldXOffset + flpPalletSize.x, flpPalletSize.y, 0.f))).IsFail() ||
			   (res = spacePlanningStaticSP.SetPalletHeight(flpPalletSize.z)).IsFail())
				break;

			// 중앙 흡착 그리퍼: 폭·깊이·높이 1.5, 1.5, 1.0, pivot 위 밑면 간격 0.5.
			// Centered suction gripper: width/depth/height 1.5, 1.5, 1.0; bottom offset 0.5 above the pivot.
			// 팔레트·아이템과 같은 단위이며 실제 그리퍼 치수에 맞춰 설정합니다.
			// Use the same units as the pallet/items and adjust these values to the actual gripper.
			if((res = spacePlanningStaticSP.SetApproachClearanceBox(1.5f, 1.5f, 1.f, .5f)).IsFail())
				break;

			bool bFailed = false;
			for(size_t i = 0; i < vctItemSpecs.size(); ++i)
			{
				if((res = spacePlanningStaticSP.AddItemSpec(vctItemSpecs[i])).IsFail())
				{
					bFailed = true;
					break;
				}
			}

			if(bFailed)
				break;

			SpacePlanning::SStaticListParameters params;
			params.itemCounts.Resize(static_cast<int64_t>(vctItemCounts.size()));
			for(size_t i = 0; i < vctItemCounts.size(); ++i)
				params.itemCounts[static_cast<int64_t>(i)] = vctItemCounts[i];

			if((res = spacePlanningStaticSP.SetStaticListParameters(params)).IsFail() ||
			   (res = spacePlanningStaticSP.EnableImmediateScoreEvaluation(false)).IsFail())
				break;

			if((res = spacePlanningStaticSP.Learn()).IsFail() ||
			   (res = spacePlanningStaticSP.SetExecutionMode(SpacePlanning::EExecutionMode_EvaluateScore)).IsFail() ||
			   (res = spacePlanningStaticSP.Execute()).IsFail())
				break;

			if(!spacePlanningStaticSP.HasValidOptimalStrategy())
				res = EResult_NoResult;
		}
		while(false);

		return res;
	}

	// 캐시가 유효하면 Load, 아니면 Learn 후 Save // Load a valid cache, otherwise learn and save
	CResult LearnOrLoadModel(CSpacePlanningStaticSP& spacePlanningStaticSP, const CFLString<wchar_t>& flsCache, const CFLString<wchar_t>& flsSource,
	                         const CFLPoint3<float>& flpPalletSize, float f32WorldXOffset, const std::vector<SpacePlanning::SItemSpec>& vctItemSpecs,
	                         const std::vector<int32_t>& vctItemCounts)
	{
		CResult res = EResult_UnknownError;

		// 캐시가 소스보다 최신이면 학습 결과를 불러옴 // Load the learned result from a newer cache
		if(IsCacheUpToDate(flsCache, flsSource))
		{
			res = spacePlanningStaticSP.Load(flsCache);

			// PartialOK 는 파라미터만 로드된 상태이므로 재학습 필요 // PartialOK means parameters were loaded but learning is required
			if(res.IsOK() && spacePlanningStaticSP.IsLearned() && spacePlanningStaticSP.HasValidOptimalStrategy())
			{
				wprintf(L"Loaded cached model: %s\n", flsCache.GetString());
				return res;
			}
		}

		// ConfigureAndLearn 이 Clear 하므로 부분 로드 상태여도 안전 // ConfigureAndLearn clears any partial-load state
		if((res = ConfigureAndLearn(spacePlanningStaticSP, flpPalletSize, f32WorldXOffset, vctItemSpecs, vctItemCounts)).IsFail())
			return res;

		// 저장 실패는 예제 진행에 치명적이지 않으므로 경고만 출력 // Save failure is non-fatal for this example
		const CResult resSave = spacePlanningStaticSP.Save(flsCache);
		if(resSave.IsFail())
			wprintf(L"Warning: failed to cache model (%s): %s\n", flsCache.GetString(), resSave.GetString());
		else
			wprintf(L"Learned and cached model: %s\n", flsCache.GetString());

		return res;
	}

	// 수동으로 관리하는 배치를 재생하여 world 객체 생성 // Replay manually tracked placements as world objects
	CResult BuildPalletObjects(const CSpacePlanningStaticSP& source, const SPalletState& pallet, CFL3DObjectGroup& flog)
	{
		CSpacePlanningStaticSP replay;
		CResult res = replay.Assign(source);
		if(res.IsFail())
			return res;
		if((res = replay.ClearInteractiveStates()).IsFail() ||
		   (res = replay.SetExecutionMode(SpacePlanning::EExecutionMode_Interactive)).IsFail() ||
		   (res = replay.SelectStrategy(SpacePlanning::SSpacePlanningStrategyId(SpacePlanning::EStrategyGroup_Online, 0))).IsFail() ||
		   (res = replay.Execute()).IsFail())
			return res;

		for(size_t i = 0; i < pallet.vctItems.size(); ++i)
		{
			const SpacePlanning::SPlacementInfo& placement = pallet.vctItems[i].placement;
			if((res = replay.PushItem(placement.i32ItemIndex)).IsFail() ||
			   (res = replay.AddPlacement(placement)).IsFail())
				return res;
		}
		return replay.Get3DObject(flog);
	}

	// 팔레트와 배치된 품목을 뷰에 그리기 // Draw the pallet and placed items into the view
	CResult PushPalletToView(CGUIView3DWrap& view3D, const CSpacePlanningStaticSP& source, const SPalletState& pallet)
	{
		CFL3DObjectGroup flog;
		CResult res = BuildPalletObjects(source, pallet, flog);
		if(res.IsFail())
			return res;
		const int32_t i32PalletIndex = source.GetItemSpecCount();
		for(int32_t i = i32PalletIndex; i < flog.GetObjectCount(); ++i)
		{
			int32_t i32ObjIndex = 0;
			if((res = view3D.PushObject(*flog.GetObjectByIndex(i), &i32ObjIndex)).IsFail())
				return res;
			((CGUIView3DObject*)view3D.GetView3DObject(i32ObjIndex))->SetOpacity(i == i32PalletIndex ? 0.15f : 0.6f);
		}
		return res;
	}

	// source 의 상단 물품을 dstAlg 추천 위치로 모두 이송 // Move all top-pickable source items to destination recommendations
	CResult TransferAllItems(SPalletState& srcPallet, CSpacePlanningStaticSP& dstAlg, SPalletState& dstPallet,
	                         const std::vector<SpacePlanning::SItemSpec>& vctItemSpecs, const wchar_t* pwcsLabel,
	                         const std::function<CResult()>& fnOnStep)
	{
		CResult res = EResult_UnknownError;

		do
		{
			if((res = dstAlg.ClearInteractiveStates()).IsFail())
				break;

			if((res = dstAlg.SetExecutionMode(SpacePlanning::EExecutionMode_Interactive)).IsFail() ||
			   (res = dstAlg.Execute()).IsFail())
				break;

			// 현재 상단 물품을 목적지 대기열에 추가 // Push currently top-pickable items into the destination queue
			bool bFailed = false;
			for(size_t i = 0; i < srcPallet.vctItems.size(); ++i)
			{
				if(srcPallet.vctCountAbove[i] != 0)
					continue;

				if((res = dstAlg.PushItem(srcPallet.vctItems[i].i32ItemSpecIndex)).IsFail())
				{
					bFailed = true;
					break;
				}
			}

			if(bFailed)
				break;

			int32_t i32Step = 0;
			while(!srcPallet.vctItems.empty())
			{
				// 목적지 추천 물품/위치 조회 // Get the next destination recommendation
				SpacePlanning::SPlacementInfo placement;
				if((res = dstAlg.GetRecommendedNextPlacement(placement)).IsFail())
					break;

				// 목적지에 추천 위치 그대로 배치 // Place into the destination at the recommended position
				if((res = dstAlg.AddPlacement(placement)).IsFail())
					break;

				dstPallet.AddInstance(MakeItemInstance(vctItemSpecs, placement));

				// 같은 타입의 상단 물품 제거 // Remove a top item of the recommended type
				std::vector<int32_t> vctNewlyPickable;
				if((res = srcPallet.RemovePickableOfType(placement.i32ItemIndex, vctNewlyPickable)).IsFail())
					break;

				for(size_t k = 0; k < vctNewlyPickable.size(); ++k)
				{
					const int32_t i32Idx = vctNewlyPickable[k];
					if((res = dstAlg.PushItem(srcPallet.vctItems[i32Idx].i32ItemSpecIndex)).IsFail())
					{
						bFailed = true;
						break;
					}
				}

				if(bFailed)
					break;

				++i32Step;
				wprintf(L"[%s] step %2d: picked item type %d -> placed at world [%.1f, %.1f, %.1f]  (source left: %d)\n",
					pwcsLabel, i32Step, placement.i32ItemIndex,
					placement.flpPosition.x, placement.flpPosition.y, placement.flpPosition.z,
					static_cast<int32_t>(srcPallet.vctItems.size()));

				if(fnOnStep && (res = fnOnStep()).IsFail())
					break;
			}
		}
		while(false);

		return res;
	}
}

int main()
{
	// FLImaging(R) 라이브러리 사용 전 반드시 한 번 호출
	// Must be called once before using any FLImaging(R) features.
	CLibraryUtilities::Initialize();

	// 3D 뷰 선언 // Declare 3D view
	CGUIView3DWrap view3DResult;

	CResult res = EResult_UnknownError;

	do
	{
		// 물품 사양과 개수 설정 // Set item specs and counts
		std::vector<SpacePlanning::SItemSpec> vctItemSpecs;
		vctItemSpecs.push_back(SpacePlanning::SItemSpec(3.f, 4.f, 3.f));
		vctItemSpecs.push_back(SpacePlanning::SItemSpec(2.f, 5.9f, 4.3f));
		vctItemSpecs.push_back(SpacePlanning::SItemSpec(4.f, 3.5f, 3.f));
		vctItemSpecs.push_back(SpacePlanning::SItemSpec(5.f, 2.5f, 3.f));

		std::vector<int32_t> vctItemCounts;
		vctItemCounts.push_back(4);
		vctItemCounts.push_back(3);
		vctItemCounts.push_back(3);
		vctItemCounts.push_back(3);

		const CFLPoint3<float> flpPalletSizeA(9.f, 10.f, 12.f);
		const CFLPoint3<float> flpPalletSizeB(10.f, 9.f, 11.f);

		// A/B 팔레트를 서로 다른 사양으로 학습 // Learn pallets A/B with different specs
		CSpacePlanningStaticSP spacePlanningStaticSPA;
		CSpacePlanningStaticSP spacePlanningStaticSPB;

		// 모델 캐시 파일 설정 // Set model cache files
		const CFLString<wchar_t> flsSource = GetExecutablePath();
		CFLString<wchar_t> flsCacheA, flsCacheB;
		flsCacheA.Format(L"SpacePlanningStaticRoundTrip_A.%s", spacePlanningStaticSPA.GetFileExtension());
		flsCacheB.Format(L"SpacePlanningStaticRoundTrip_B.%s", spacePlanningStaticSPB.GetFileExtension());

		if((res = LearnOrLoadModel(spacePlanningStaticSPA, flsCacheA, flsSource, flpPalletSizeA, 0.f, vctItemSpecs, vctItemCounts)).IsFail())
		{
			ErrorPrint(res, "Failed to prepare model for pallet A.\n");
			break;
		}

		if((res = LearnOrLoadModel(spacePlanningStaticSPB, flsCacheB, flsSource, flpPalletSizeB, 18.f, vctItemSpecs, vctItemCounts)).IsFail())
		{
			ErrorPrint(res, "Failed to prepare model for pallet B.\n");
			break;
		}

		// 학습 결과로 A 의 초기 적재 상태 구성 // Build initial pallet A state from learned placements
		SPalletState palletA;
		SPalletState palletB;

		SpacePlanning::CFLPlacementInfoArray learnedA;
		if((res = spacePlanningStaticSPA.GetLearnedPlacements(learnedA)).IsFail())
		{
			ErrorPrint(res, "Failed to get learned placements for pallet A.\n");
			break;
		}

		for(int64_t i = 0; i < learnedA.GetCount(); ++i)
		{
			const SpacePlanning::SPlacementInfo& p = learnedA[i];
			palletA.AddInstance(MakeItemInstance(vctItemSpecs, p));
		}

		// 3D 뷰 생성 // Create 3D view
		if((res = view3DResult.Create(600, 0, 1300, 650)).IsFail())
		{
			ErrorPrint(res, "Failed to create the 3D view.\n");
			break;
		}

		view3DResult.SetRenderingTransparencyMode(ERenderingTransparencyMode_DepthPeelingOIT);
		view3DResult.SetRenderingResolutionScale(2);

		view3DResult.GetLayer(0).DrawTextCanvas(CFLPoint<double>(0, 0), L"Static SP Round Trip - pick top items only", YELLOW, BLACK, 20);

		bool bZoomFitted = false;

		// 매 스텝 두 팔레트 다시 그리기 // Redraw both pallets on each step
		std::function<CResult()> fnRender = [&]() -> CResult
		{
			if(!view3DResult.IsAvailable())
				return EResult_NoResult;

			view3DResult.Lock();
			view3DResult.ClearObjects();

			CResult resRender = PushPalletToView(view3DResult, spacePlanningStaticSPA, palletA);
			if(resRender.IsOK())
				resRender = PushPalletToView(view3DResult, spacePlanningStaticSPB, palletB);

			if(!bZoomFitted)
			{
				view3DResult.ZoomFit();
				bZoomFitted = true;
			}

			view3DResult.Unlock();
			view3DResult.Invalidate(true);

			CThreadUtilities::Sleep(500);
			return resRender;
		};

		// 초기 상태 표시 // Show the initial state
		if((res = fnRender()).IsFail())
		{
			ErrorPrint(res, "Failed to render pallets.\n");
			break;
		}

		// A -> B 이송 // Transfer A -> B
		wprintf(L"Starting transfer A->B.\n");
		if((res = TransferAllItems(palletA, spacePlanningStaticSPB, palletB, vctItemSpecs, L"A->B", fnRender)).IsFail())
		{
			if(view3DResult.IsAvailable())
				ErrorPrint(res, "Transfer A->B failed.\n");
			break;
		}

		wprintf(L"A->B complete. Switching to B->A after 2 seconds.\n");
		CThreadUtilities::Sleep(2000);

		// B -> A 이송 (왕복) // Transfer B -> A (round trip)
		wprintf(L"Starting transfer B->A.\n");
		if((res = TransferAllItems(palletB, spacePlanningStaticSPA, palletA, vctItemSpecs, L"B->A", fnRender)).IsFail())
		{
			if(view3DResult.IsAvailable())
				ErrorPrint(res, "Transfer B->A failed.\n");
			break;
		}

		wprintf(L"Round trip complete.\n");

		// 3D 뷰가 종료될 때 까지 기다림 // Wait for the 3D view to close
		while(view3DResult.IsAvailable())
			CThreadUtilities::Sleep(1);
	}
	while(false);

	return 0;
}
