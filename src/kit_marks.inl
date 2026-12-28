// White cutouts for the loadout selector and combat HUD. Mote uses the
// open space after the six drives on the last row of the atlas.
namespace kitArt {
constexpr Rectangle region(Diver d,bool alt,int slot) {
    if(d==Diver::Mote)return {float(730+(3*int(alt)+slot)*112),1160,100,100};
    const int index=(2*static_cast<int>(d)+int(alt))*3+slot;
    return {float(22+index*112),1038,100,100};
}
static_assert(region(Diver::Vesper,false,0).y>=234+3*198+stamp);
static_assert(region(Diver::Sable,true,2).x+100<=2048 && region(Diver::Sable,true,2).y+100<=1152);
static_assert(gridUi::region(Drive(driveCount-1)).x+106+12<=region(Diver::Mote,false,0).x);
static_assert(region(Diver::Mote,true,2).x+100+12<=1470 && region(Diver::Mote,true,2).y+100<=1280);

// Repeat the four-point star of the instrument on each spell. The flared
// tips and open corners keep it distinct from a plain diamond at HUD size.
void star(Pen p,float x,float y,float w,float h) {
    for(float a:{-w,w})for(float b:{-h,h})
        p.quad(x,y,x+a,y,x+.33f*a,y+.33f*b,x,y+b);
}

void starfall(Pen p) {
    star(p,34,66,30,30);
    p.tri(45,46,90,6,54,55);
    p.tri(26,33,61,7,37,34);
    p.tri(66,63,94,39,67,74);
}

void weapon(Pen p,Diver d,bool alt) {
    if(d==Diver::Vesper) {
        p.line(13,87,35,65,12);
        p.line(16,51,49,84,10);
        if(!alt) {
            // The split spine and the cutting edge meet at the clipped tip.
            p.quad(27,52,67,12,90,10,39,64);
            p.quad(43,69,89,16,83,37,50,70);
        } else {
            // One deep return hook, with a separate drop under the throat.
            p.quad(26,52,54,19,87,10,42,68);
            p.quad(65,22,87,10,91,41,74,55);
            p.tri(73,37,91,41,64,66);
            p.diamond(67,80,9,12);
        }
    } else if(d==Diver::Rook) {
        p.line(14,86,56,44,13);
        p.line(10,76,24,90,9);
        if(!alt) {
            // Piston hammer with a separate striking die and twin guides.
            p.quad(23,31,42,12,76,46,57,65);
            p.line(22,21,32,11,8);
            p.line(59,57,70,68,8);
            p.line(69,47,80,58,8);
            p.line(60,79,90,49,11);
        } else {
            // A wider shoe and two open slots in the Kiln's fire grate.
            p.quad(18,34,36,16,67,47,49,65);
            p.line(38,20,51,7,10);
            p.line(51,32,58,25,10);
            for(float i:{0.f,13.f,26.f}) p.line(44+i,55-i,62+i,73-i,8);
            p.line(50,80,93,37,12);
        }
    } else if(d==Diver::Mote) {
        p.line(11,89,48,52,11);
        p.diamond(14,86,10,10);
        if(!alt) {
            // Open brass orbit, a suspended star and a separate satellite.
            p.line(31,51,49,69,8);
            p.arc(62,38,26,-16,286,9);
            p.diamond(81,19,10,10);
            star(p,62,38,17,17);
        } else {
            // The three tines each carry the head of a bolt.
            p.line(45,55,79,21,10);
            p.quad(69,17,94,6,83,31,69,31);
            p.path({{42,58},{39,37},{56,20}},9);
            p.quad(48,16,67,6,58,28,48,26);
            p.path({{42,58},{63,61},{80,44}},9);
            p.quad(74,52,72,42,94,33,84,52);
        }
    } else if(!alt) {
        p.quad(5,37,33,37,30,52,5,63);
        p.quad(29,51,44,51,34,79,20,79);
        p.quad(23,32,63,32,54,56,23,56);
        p.quad(32,18,57,18,54,26,28,26);
        p.rect(54,32,94,41);
        p.rect(53,48,87,56);
        p.quad(46,55,56,55,61,70,50,70);
    } else {
        // Turn Scatter toward the viewer. All three sockets stay open at
        // 28 px, with the long centre barrel above the two lower muzzles.
        p.arc(67,24,12,0,360,8);
        p.arc(50,52,12,0,360,8);
        p.arc(81,52,12,0,360,8);
        p.rect(61,36,70,54);
        p.quad(36,30,66,32,72,44,37,44);
        p.rect(32,35,44,46);
        p.quad(5,38,34,38,34,49,5,60);
        p.quad(18,39,34,24,56,24,37,49);
        p.quad(23,48,37,48,28,78,13,78);
        p.quad(44,65,56,65,62,80,49,80);
    }
}

void mobility(Pen p,Diver d,bool alt) {
    const auto chevron=[&](float x,float y){
        p.quad(x,50-y,x+16,50-y,x+y+16,50,x+y,50);
        p.quad(x+y,50,x+y+16,50,x+16,50+y,x,50+y);
    };
    if(d==Diver::Vesper) {
        chevron(43,34);
        if(!alt) {
            chevron(17,26);
            p.tri(3,50,26,44,26,56);
        } else {
            // Phase cut slices straight through the two trailing streaks.
            p.quad(12,92,29,26,43,7,34,70);
            p.tri(3,48,20,39,17,50);
            p.tri(44,55,64,49,47,44);
        }
    } else if(d==Diver::Rook) {
        if(!alt) {
            // Rook's armoured visor drives straight into the impact.
            p.quad(12,40,36,17,53,17,69,40);
            p.quad(18,35,37,37,31,62,12,62);
            p.quad(26,50,67,50,57,79,24,66);
            p.tri(4,45,22,45,15,54);
            p.tri(75,35,80,13,90,20);
            p.tri(76,47,96,41,96,53);
            p.tri(74,59,92,70,82,79);
        } else {
            chevron(46,31);
            p.tri(6,24,39,32,58,53);
            p.quad(11,43,57,54,42,71,24,71);
            p.tri(5,81,22,60,33,70);
        }
    } else if(d==Diver::Mote) {
        // The dash starts at a small glint and ends in a sharp flash.
        // Nova Step has a wider impact with four detached splinters.
        star(p,17,50,14,23);
        if(!alt) {
            p.tri(17,27,54,20,42,31);
            p.tri(17,73,42,69,54,80);
            star(p,65,50,31,44);
        } else {
            star(p,63,50,32,35);
            p.tri(46,30,26,12,39,9);
            p.tri(46,70,39,91,26,88);
            p.tri(79,30,85,9,97,15);
            p.tri(79,70,97,85,85,91);
        }
    } else if(!alt) {
        // Lead the hips with the helmet. The arm trails the motion and a
        // long skid under the forward heel keeps the raised knee legible.
        p.diamond(50,18,11,12);
        p.quad(31,28,46,36,37,62,20,59);
        p.line(34,32,7,47,9);
        p.line(27,59,54,42,12);
        p.line(52,41,76,63,12);
        p.line(29,64,91,64,11);
        p.tri(79,66,95,52,93,66);
        p.tri(10,79,77,75,58,85);
        p.tri(4,64,15,56,14,65);
    } else {
        // The trap deposits a live arc between two grounded contacts.
        p.rect(8,33,19,75); p.rect(81,33,92,75);
        p.rect(4,72,26,82); p.rect(74,72,96,82);
        p.rect(15,42,33,51); p.rect(67,42,86,51);
        p.quad(49,13,67,13,51,39,31,50);
        p.quad(31,50,43,39,68,39,58,50);
        p.tri(48,48,60,48,37,83);
    }
}

// Only generated at atlas creation. Rotate the four surge bolts and twelve
// rail tracers around the same centre so the pattern survives downsampling.
void radial(Pen p,int count) {
    for(int i=0;i<count;++i) {
        const float angle=i*(2.f*PI/count),s=std::sin(angle),c=std::cos(angle);
        const auto point=[&](float u,float v){return Vector2{50+c*u-s*v,50+s*u+c*v};};
        const auto tri=[&](Vector2 a,Vector2 b,Vector2 c){p.tri(a.x,a.y,b.x,b.y,c.x,c.y);};
        if(count==4) {
            const auto root=point(-10,-14),heel=point(1,-14),elbow=point(16,-31);
            const auto tip=point(13,-48),hook=point(-12,-24),neck=point(5,-31),knee=point(-3,-24);
            tri(hook,tip,neck);
            tri(hook,neck,elbow);
            tri(hook,elbow,knee);
            tri(knee,elbow,heel);
            tri(root,knee,heel);
        } else {
            auto a=point(-5,-34),b=point(5,-34);
            tri(a,b,point(0,-47));
            tri(a,b,point(0,-15));
        }
    }
    if(count==4) p.diamond(50,50,10,10);
    else p.arc(50,50,10,0,360,7);
}
void ultimate(Pen p,Diver d,bool alt) {
    if(d==Diver::Vesper && !alt) {
        radial(p,4); // Tempest discharges away from the centre.
    } else if(d==Diver::Vesper) {
        // Undertow curls in toward a thin, upright rift.
        p.diamond(50,50,9,25);
        p.arc(50,50,39,181,304,10);
        p.arc(50,50,39,1,124,10);
        p.tri(4,42,26,39,32,69);
        p.tri(96,58,74,61,68,31);
    } else if(d==Diver::Rook && !alt) {
        // A single zigzag of empty space cleaves two rising rows of slabs.
        p.quad(41,10,57,10,29,50,20,45);
        p.quad(20,45,48,51,20,88,11,88);
        p.quad(67,11,75,35,69,48,47,42);
        p.quad(63,39,75,35,89,88,35,88);
        p.tri(8,29,24,22,18,41);
        p.tri(82,35,96,47,85,54);
    } else if(d==Diver::Rook) {
        // Burning nova. The central flame sits above two outward vents.
        p.quad(24,58,27,33,46,53,49,79);
        p.quad(37,51,51,5,63,40,48,79);
        p.quad(51,79,64,45,78,28,73,61);
        p.tri(4,55,48,89,15,79);
        p.tri(96,55,85,79,52,89);
    } else if(d==Diver::Mote && !alt) {
        // North Star concentrates its light into one long beam.
        star(p,50,29,35,26);
        p.quad(45,41,55,41,59,95,41,95);
        p.tri(34,45,29,84,20,81);
        p.tri(66,45,80,81,71,84);
    } else if(d==Diver::Mote) {
        // Supernova expands in all directions through the broken halo.
        star(p,50,50,45,45);
        for(int i=0;i<4;++i)p.arc(50,50,33,16.f+90.f*i,74.f+90.f*i,9);
        for(float x:{16.f,84.f})for(float y:{16.f,84.f})p.diamond(x,y,7,7);
    } else if(!alt) {
        // The centre of Skywire travels between two parallel side lanes.
        for(int i=-1;i<=1;++i) {
            const float x=58.f+25*i,y=i?20.f:5.f;
            p.quad(x-18,95-y*.5f,x-5,y+13,x+6,y+13,x-10,95-y*.5f);
            p.tri(x-6,y+15,x+4,y,x+7,y+15);
        }
    } else radial(p,12);
}
} // namespace kitArt

void paintKitMarks() {
    for(int i=0;i<diverCount;++i) for(bool alt:{false,true}) {
        const auto d=Diver(i);
        const auto pen=[&](int slot){
            const auto r=kitArt::region(d,alt,slot);
            return Pen{r.x,r.y,r.width*.01f};
        };
        kitArt::weapon(pen(0),d,alt);
        kitArt::mobility(pen(1),d,alt);
        kitArt::ultimate(pen(2),d,alt);
    }
}

// Pick the variant per slot, so mixed loadouts match their in-run controls.
// Coordinates, size, tint and opacity have the same meaning as Canvas::icon.
void kitMark(const Canvas& c,Diver d,bool alt,int ability,float x,float y,float size,Color color) {
    if(!validDiver(d) || ability<0 || ability>2 || size<=0 || !color.a) return;
    c.stampRegion(kitArt::region(d,alt,ability),x-size*.5f,y-size*.5f,size,size,color);
}
