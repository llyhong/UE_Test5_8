#include "UI/PhotoStoryWidget.h"

void UPhotoStoryWidget::BuildScript()
{
	if (bReadingAlbum)
	{
		Title = TEXT("外婆的老照片   /   店里的记事簿");
		Lines.Add({ TEXT("Book"), TEXT("菜谱封底"), TEXT("小杨带狗，肉另煮，不放盐。") });
		if (Scene > EPhotoScene::Yang)
			Lines.Add({ TEXT("Yang"), TEXT("巡山员小杨"), TEXT("靠门的座位，给黑狗留一只小碗。") });
		if (Scene > EPhotoScene::Li)
			Lines.Add({ TEXT("Li"), TEXT("李爷爷"), TEXT("退休中医。灶左边第二颗钉子上，挂着他常用的汤勺。") });
		if (Scene > EPhotoScene::Bai)
			Lines.Add({ TEXT("Bai"), TEXT("小白"), TEXT("总带着透明伞，记得旧后门外的葱。") });
		if (Scene > EPhotoScene::Photograph)
			Lines.Add({ TEXT("Old"), TEXT("开张第一天"), TEXT("年轻的外婆和三位老客。") });
		if (Scene > EPhotoScene::Meat)
			Lines.Add({ TEXT("Menu"), TEXT("外婆的旧菜单"), Scene == EPhotoScene::Soup ? TEXT("白水煮肉") :
				Scene == EPhotoScene::Egg ? TEXT("白水煮肉   /   山菌汤") : TEXT("白水煮肉   /   山菌汤   /   葱花煎蛋") });
		if (Scene == EPhotoScene::Complete)
			Lines.Add({ TEXT("Both"), TEXT("重聚一桌"), TEXT("新旧两张合照，挂在了一起。") });
		Lines.Last().Action = TEXT("合上记事簿");
		return;
	}

	switch (Scene)
	{
	case EPhotoScene::Home:
		Title = TEXT("一   /   重新开门");
		Lines = {
			{ TEXT("Village"), TEXT("我"), TEXT("辞掉城里的工作，坐了六小时大巴。下车时，村口的便利店刚卷起铁门。") },
			{ TEXT("Village"), TEXT("快递员小青"), TEXT("哎，回来啦！上车，包裹你抱着。我这趟正好去你外婆店里。") },
			{ TEXT("Bridge"), TEXT("小青"), TEXT("公路尽头那片竹林还认得吧？过了旧石桥就是土地庙。台阶上全是青苔，当心滑。") },
			{ TEXT("Fridge"), TEXT("我"), TEXT("山脚下的小餐馆，钥匙拧了两次才开。厨房里那台老冰箱还在嗡嗡响。"), TEXT("拉开柜台抽屉") },
			{ TEXT("Book"), TEXT("我"), TEXT("抽屉卡住了。往下一摸，柜台底下压着外婆的手写菜谱，纸上沾了一圈油。"), TEXT("翻到封底") },
			{ TEXT("Book"), TEXT("外婆的字"), TEXT("小杨带狗，肉另煮，不放盐。") },
			{ TEXT("Book"), TEXT("我"), TEXT("冰箱又嗡了一声。外婆，今天换我来掌勺了。"), TEXT("合上菜谱") },
		};
		break;
	case EPhotoScene::Yang:
		Title = TEXT("二   /   靠门的座位");
		Lines = {
			{ TEXT("Table"), TEXT("我"), TEXT("打烊了。小杨又从门口探进头来，这回脚边跟着一条黑狗。") },
			{ TEXT("Yang"), TEXT("巡山员小杨"), TEXT("今天那盘煎蛋，边儿脆，跟她煎的一样。以前我就坐在能看见它的地方。") },
			{ TEXT("Yang"), TEXT("我"), TEXT("怪不得你惦记着门口。外婆还特意写了：带狗，肉另煮，不放盐。") },
			{ TEXT("Yang"), TEXT("巡山员小杨"), TEXT("她还记着啊。对了，李爷爷说想来尝尝你自己琢磨的菜。"), TEXT("收好菜谱") },
		};
		break;
	case EPhotoScene::Li:
		Title = TEXT("二   /   顺手");
		Lines = {
			{ TEXT("Li"), TEXT("李爷爷"), TEXT("你那道新菜，值得留在菜单上。找汤勺呢？灶左边，第二颗钉子。") },
			{ TEXT("Li"), TEXT("我"), TEXT("他头都没回，一伸手就取下来了。") },
			{ TEXT("Li"), TEXT("退休中医李爷爷"), TEXT("我退休前常在这儿歇脚。你问头一回？那会儿……门前还没这条公路。"), TEXT("记下老客") },
		};
		break;
	case EPhotoScene::Bai:
		Title = TEXT("二   /   雨停以前");
		Lines = {
			{ TEXT("Bai"), TEXT("我"), TEXT("白裙女孩收起透明伞，顺手往墙上一推。那里只剩下一道浅浅的门框。") },
			{ TEXT("Bai"), TEXT("小白"), TEXT("啊，又忘了。以前从后门出去，两步就能摘到葱。") },
			{ TEXT("Bai"), TEXT("我"), TEXT("那扇门在我出生前就封上了。她说她叫小白，住在山上的民宿。"), TEXT("打烊后理照片") },
		};
		break;
	case EPhotoScene::Photograph:
		Title = TEXT("三   /   相框背面");
		Lines = {
			{ TEXT("Table"), TEXT("我"), TEXT("打烊了。擦到照片墙最上面那只相框时，背板里沙沙响了一声。"), TEXT("拆开旧相框") },
			{ TEXT("Old"), TEXT("我"), TEXT("一张合照滑落下来。背后写着「开张第一天」。算起来，已经过去几十年了。") },
			{ TEXT("Old"), TEXT("我"), TEXT("店门口，年轻的外婆身边站着白胡子老人、牵黑狗的男人，还有白裙女孩。") },
			{ TEXT("Old"), TEXT("我"), TEXT("连小白那枚歪掉的发夹都一样。他们三个，一点也没变。"), TEXT("翻看照片背面") },
			{ TEXT("Book"), TEXT("我"), TEXT("背面还粘着半页菜单，菜名都撕掉了。下回上菜，得问问他们。"), TEXT("夹进菜谱") },
		};
		break;
	case EPhotoScene::Meat:
		Title = TEXT("四   /   留一小碗");
		Lines = {
			{ TEXT("Yang"), TEXT("巡山员小杨"), TEXT("照片里这小家伙嘴边都是汤。她总在下调料前，给它单独盛一碗。"), TEXT("红烧肉"), TEXT("白水煮肉"), TEXT("翻翻封底。它那碗，一粒盐也不能有。"), true },
			{ TEXT("Menu"), TEXT("旧菜单   1 / 3"), TEXT("白水煮肉。另起小锅，不放盐。碗摆在靠门那张桌子底下。"), TEXT("记进菜谱") },
		};
		break;
	case EPhotoScene::Soup:
		Title = TEXT("四   /   第二颗钉子");
		Lines = {
			{ TEXT("Li"), TEXT("李爷爷"), TEXT("你外婆说，医馆关得晚，给我留着锅。菌子要用小火煨，满屋子都是山里的味道。"), TEXT("山菌汤"), TEXT("萝卜凉菜"), TEXT("我那把长柄汤勺，就是为了舀锅底的菌子。") },
			{ TEXT("Menu"), TEXT("旧菜单   2 / 3"), TEXT("山菌汤。小火慢煨，给晚归的人留一碗。"), TEXT("记进菜谱") },
		};
		break;
	case EPhotoScene::Egg:
		Title = TEXT("四   /   两步远的葱");
		Lines = {
			{ TEXT("Bai"), TEXT("小白"), TEXT("她煎的蛋边上脆脆的，端上桌才撒葱花。我去后门摘，正好赶得上。"), TEXT("蒸蛋羹"), TEXT("葱花煎蛋"), TEXT("用平底锅，煎到边缘翘起来。"), true },
			{ TEXT("Menu"), TEXT("旧菜单   3 / 3"), TEXT("葱花煎蛋。葱花最后撒。三行都填好了，等打烊，请大家回来吧。"), TEXT("合上菜谱") },
		};
		break;
	case EPhotoScene::Reunion:
		Title = TEXT("四   /   重聚一桌");
		Lines = {
			{ TEXT("Old"), TEXT("我"), TEXT("我把旧照片发给了三个人。「今晚打烊后，老位子，来吃饭吧。」"), TEXT("发出邀请") },
			{ TEXT("Yang"), TEXT("巡山员小杨"), TEXT("好。带狗。") },
			{ TEXT("Meal"), TEXT("李爷爷"), TEXT("这汤正好。来，小白，给你留了个焦边儿的。") },
			{ TEXT("Meal"), TEXT("小白"), TEXT("别收碗！趁热气还在，我们也拍一张。"), TEXT("按下快门") },
			{ TEXT("Both"), TEXT("我"), TEXT("新合照挂在老照片旁边。我把门牌翻回了「营业中」。"), TEXT("继续营业") },
		};
		break;
	default: break;
	}
}
