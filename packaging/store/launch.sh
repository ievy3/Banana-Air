#!/bin/bash
# Banana Air 실행: 앱 메뉴의 항목(store/tiles/Banana Air.sh)이 부른다. 받아 둔 새 버전이 있으면 앱이 꺼져 있는 지금 제자리에 넣는다.
# 넣는 도중에 전원이 꺼져도 이 파일은 온전해야 하므로 작게 두고, 되도록 바꾸지 않는다. 중괄호는 다 읽은 뒤에 실행하게 하려는 것이다.
{
	D=$(cd "$(dirname "$0")" && pwd)
	if [ -s "$D/.update/ready" ]; then
		BA_UPDATED=$(bash "$D/.update/store/apps/bananaair/put.sh" "$D" 2>&1)
		export BA_UPDATED
	fi
	exec bash "$D/run.sh"
}
