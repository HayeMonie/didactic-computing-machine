#include "BogSkillCards.h"

static const FBogSkillDef GBogSkillCards[BogSkillCardCount]={
    {1,EBogSkillKind::Advance,false,false,TEXT("回马枪助推"),TEXT("落后或追前一名"),TEXT("瞬时前向冲量"),FLinearColor(.13f,.91f,.92f,1)},
    {2,EBogSkillKind::Advance,false,false,TEXT("侧线飘移"),TEXT("进入分岔或急弯"),TEXT("横移并保留速度"),FLinearColor(.13f,.91f,.92f,1)},
    {3,EBogSkillKind::Advance,false,false,TEXT("跳台弹射"),TEXT("低矮杆或球群前"),TEXT("向上跳过障碍"),FLinearColor(.13f,.91f,.92f,1)},
    {4,EBogSkillKind::Advance,false,false,TEXT("黏轨冲刺"),TEXT("中段直道"),TEXT("贴地直线提速"),FLinearColor(.13f,.91f,.92f,1)},
    {5,EBogSkillKind::Advance,false,false,TEXT("镜像弹射"),TEXT("贴近对手或障碍"),TEXT("放出减速残影，自身推进"),FLinearColor(.13f,.91f,.92f,1)},
    {6,EBogSkillKind::Advance,false,false,TEXT("终点弹弓"),TEXT("进入终点前直道"),TEXT("朝终点短促加速"),FLinearColor(.13f,.91f,.92f,1)},
    {7,EBogSkillKind::Advance,false,false,TEXT("逆风借力"),TEXT("顶风段"),TEXT("抵消风阻并提速"),FLinearColor(.13f,.91f,.92f,1)},
    {8,EBogSkillKind::Advance,false,false,TEXT("穿透护罩"),TEXT("挤进球群或窄口"),TEXT("短时忽略球体碰撞"),FLinearColor(.13f,.91f,.92f,1)},
    {9,EBogSkillKind::Advance,false,false,TEXT("两次换挡"),TEXT("加速窗口未用完"),TEXT("获得第二次推进"),FLinearColor(.13f,.91f,.92f,1)},
    {10,EBogSkillKind::Advance,true,false,TEXT("尾迹抓钩"),TEXT("前方有近身对手"),TEXT("钩索跟进"),FLinearColor(.13f,.91f,.92f,1)},
    {11,EBogSkillKind::Counter,true,false,TEXT("定位铅球"),TEXT("目标领跑且近陷阱"),TEXT("加重目标"),FLinearColor(1.f,.27f,.20f,1)},
    {12,EBogSkillKind::Counter,true,false,TEXT("转弯冻结"),TEXT("目标正进急弯"),TEXT("限制目标转向"),FLinearColor(1.f,.27f,.20f,1)},
    {13,EBogSkillKind::Counter,true,false,TEXT("制动磁锁"),TEXT("目标在直线加速"),TEXT("降低目标速度"),FLinearColor(1.f,.27f,.20f,1)},
    {14,EBogSkillKind::Counter,true,false,TEXT("同轨反斥"),TEXT("75 厘米内有对手"),TEXT("两球互斥"),FLinearColor(1.f,.27f,.20f,1)},
    {15,EBogSkillKind::Counter,true,false,TEXT("断链脉冲"),TEXT("目标附近球群密集"),TEXT("打断周围推进"),FLinearColor(1.f,.27f,.20f,1)},
    {16,EBogSkillKind::Counter,true,false,TEXT("红灯裁决"),TEXT("目标即将过闸"),TEXT("目标短暂停止"),FLinearColor(1.f,.27f,.20f,1)},
    {17,EBogSkillKind::Counter,true,false,TEXT("失衡脉冲"),TEXT("目标在高台边缘"),TEXT("施加横向扰动"),FLinearColor(1.f,.27f,.20f,1)},
    {18,EBogSkillKind::Counter,true,false,TEXT("雾墙切道"),TEXT("目标在岔路前"),TEXT("迫使选择支路"),FLinearColor(1.f,.27f,.20f,1)},
    {19,EBogSkillKind::Counter,false,true,TEXT("线路断路"),TEXT("选一段可绕支路"),TEXT("设断路带，推开经过的球"),FLinearColor(1.f,.27f,.20f,1)},
    {20,EBogSkillKind::Counter,true,false,TEXT("重量交换"),TEXT("100 厘米内有对手"),TEXT("短暂交换质量"),FLinearColor(1.f,.27f,.20f,1)},
    {21,EBogSkillKind::Scene,false,false,TEXT("磁极翻面"),TEXT("球群密集进转盘"),TEXT("吸引或排斥周围球"),FLinearColor(.70f,.35f,1.f,1)},
    {22,EBogSkillKind::Scene,false,false,TEXT("风力换向"),TEXT("风区或跳跃区"),TEXT("改变风场方向"),FLinearColor(.70f,.35f,1.f,1)},
    {23,EBogSkillKind::Scene,false,true,TEXT("临时坡道"),TEXT("合法插槽或平坦区"),TEXT("生成一次短坡道"),FLinearColor(.70f,.35f,1.f,1)},
    {24,EBogSkillKind::Scene,false,true,TEXT("回旋气垫"),TEXT("急弯或减速带前"),TEXT("抑制横向甩出"),FLinearColor(.70f,.35f,1.f,1)},
    {25,EBogSkillKind::Scene,false,false,TEXT("轨道折叠"),TEXT("可绕行支路"),TEXT("缩短一小段距离"),FLinearColor(.70f,.35f,1.f,1)},
    {26,EBogSkillKind::Scene,false,false,TEXT("真孔显形"),TEXT("位于王冠转盘"),TEXT("标出真孔方向"),FLinearColor(.70f,.35f,1.f,1)},
    {27,EBogSkillKind::Scene,false,true,TEXT("路线重排"),TEXT("分岔入口"),TEXT("交换支路提示"),FLinearColor(.70f,.35f,1.f,1)},
    {28,EBogSkillKind::Scene,false,false,TEXT("机关过载"),TEXT("45 厘米内有机关"),TEXT("强化机关一次"),FLinearColor(.70f,.35f,1.f,1)},
    {29,EBogSkillKind::Scene,false,false,TEXT("时空回滚"),TEXT("失误掉洞前"),TEXT("回到0.6秒前"),FLinearColor(.70f,.35f,1.f,1)},
    {30,EBogSkillKind::Scene,false,false,TEXT("终局时停"),TEXT("最后一层转盘"),TEXT("减慢周围物体"),FLinearColor(.70f,.35f,1.f,1)},
};

const FBogSkillDef& BogSkillCard(int32 Id)
{
    return GBogSkillCards[FMath::Clamp(Id,1,BogSkillCardCount)-1];
}

const TCHAR* BogSkillKindName(EBogSkillKind Kind)
{
    switch(Kind)
    {
    case EBogSkillKind::Advance: return TEXT("推进");
    case EBogSkillKind::Counter: return TEXT("反制");
    default: return TEXT("场景");
    }
}
