$fn=90;
	difference () {rotate([90,0,0])cylinder(h=60,d=21.8, center = true); rotate([90,0,0])cylinder(h=121,d=7.9, center = true);} 
//	difference () {fluted_pillar(); rotate([90,0,0])cylinder(h=121,d=7.9, center = true);} 
	//base(); translate([0,108,0]) base();
module base(){
	translate([0,12,0]) rotate([90,0,0])
			rotate_extrude(angle=360) base_profile();}
module base_profile(){
	translate([30,6]) difference(){	circle(6);
					translate([-12,-6])	square(12);
					translate([6,3]) circle(2);
					translate([6,-3]) circle(2);}}
module fluted_pillar(){
	difference(){ pillar();
				for(i=[0:18]){
					rotate([0,-i*20,0])	hull(){
						translate([17.5,4,0])
							scale([.5,1,1])	sphere(2);
						translate([17.5,60-4,0])
							scale([.5,1,1])	sphere(2);}}}}
module pillar(){
	translate([0,60,0]) rotate([90,0,0])
			rotate_extrude(angle=360,$fn=90) square([17,60]);}
            