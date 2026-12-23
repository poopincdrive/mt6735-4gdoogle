# mt6735-4gdoogle

本项目是受到高通410随身wifi社区的启发，尝试在mt6735家族的随身wifi上运行主线linux。既然是随身wifi，那么那么肯定需要移植wifi，蓝牙和modem，而这几个驱动恰巧就是postmarkterOS的社区仓库（gitlab.com/mt6735-mainline）明确表示不想搞的驱动。

主线源码来自 https://gitlab.com/mt6735-mainline
下游源码主要参考了orangpepi的安卓sdk以及linux源码仓库，详见
http://www.orangepi.org/html/hardWare/computerAndMicrocontrollers/details/Orange-Pi-4G-IoT.html
http://www.orangepi.cn/orangepiwiki/index.php/Orange_Pi_4G-IoT


这个项目的预计适配的型号主要有三个，主控都是mt6735v(p/m)

初号机：mm01-v1.3，外形是一般的电池机，所以带sd卡槽引脚以及屏线引脚。emcp是512MB+4GB，pmic是MT6328V，另外有5633l，MT6625LN和MT6159V，充电芯片是M9157u,目前已知gpio61低电平可以使充电ic使能

二号机：mm02-v1.1，外形是充电宝。emcp512MB+4GB，pmic MT6328V，另外有5633s，MT6625LN和MT6169V，充电芯片是ip5306

三号机：ufi6735w-v1.1,外形是一般的棒子但是带sd卡槽。emcp256MB+2GB，pmicMT6328V，另外有77631-11，MT6625LN和MT6169V,无电池。

# smp的问题

由于mt6735家族的atf（trustzone.bin）没有给其他核心上电，所以在主线内核里面只有cpu0在工作。解决方法有三种，第一种是社区采用的MT6735 AArch64 boot shim（ https://gitlab.com/mt6735-mainline/bootshim ），第二种是重新编译atf和preloader，加入上电逻辑，而香橙派的源码里面有包含这两部分的源码，但我采用的是第三种，是直接移植bsp里面的上电逻辑做成驱动，这样既可以保留原来的preloader，还顺便实现了cpu hotplug。
