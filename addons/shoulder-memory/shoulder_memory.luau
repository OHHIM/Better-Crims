-- Shoulder Memory 0.27 for VISE / Darner 1.0.2.1
local bridge = require("menu_bridge").new()
local page = bridge:add_menu("aim_memory", "Shoulder Memory", "Third-person camera on foot")
local call = vise.native.call
local enabled = vise.storage.get("enabled") ~= false
local walk = vise.storage.get("walk") == true
local smooth = vise.storage.get("smooth") ~= false
local visualSide, easeStart = nil, nil
local swapped = false
local managed = false
local wheelSuspended = false
local wheelRawSeen = false
local wheelUnboundSeen = false
local wheelSavedSide, wheelSavedManaged = false, false
local pendingAimRestore = false
local lastSwap = -1000
if vise.storage.get("swapped") == true then vise.storage.set("swapped",false) end
local cam, holdoff, lastView, stale = nil, 0, nil, 0
local failed, pollAt = false, 0
local wheelDown, returnFromWheel = false, false
local retryDelay = 0
local wheelReleaseAt = nil
local chordHeld, chordReleaseAt = false, nil
local wheelPhysicalLast, wheelNativeLast = false, false

local wheelTriggerHeld = false
local lastBackend = nil
local stickWasDown = false
local stickArmed = false
local wheelRecovering = false
local function pressed(action)
    local ok,value=pcall(call,"PAD::IS_CONTROL_PRESSED","i32,u32->b",0,action)
    return ok and value==true
end
local function event(name, action)
    local ok,v=pcall(call,"PAD::"..name,"i32,u32->b",0,action)
    return ok and v==true
end
local function pad(key)
    if not vise.input or not vise.input.pad_is_down then return false end
    local ok,value=pcall(vise.input.pad_is_down,key)
    return ok and value==true
end
local function axisLT()
    if not vise.input or not vise.input.pad_axis then return false end
    local ok,value=pcall(vise.input.pad_axis,"LT")
    return ok and type(value)=="number" and value>=0.25
end
local function triggerPressed()
    return pad("LT") or pad("L2") or pad("LEFT_TRIGGER") or axisLT()
        or pressed(0xF84FA74F) or pressed(0xF8982F00)
end
local function stickPressed()
    -- Sprint-only fallback from v0.21; never use duck (Circle).
    local raw=pad("LS") or pad("L3") or pad("LEFT_STICK")
    local sprint=pressed(0x8FFC75D6) or event("IS_CONTROL_JUST_PRESSED",0x8FFC75D6)
    local ok,v=pcall(call,"PAD::GET_CONTROL_UNBOUND_NORMAL","i32,u32->f32",0,0x8FFC75D6)
    return raw or sprint or (ok and type(v)=="number" and v>0.5)
end
local function wheelUnbound()
    local ok,v=pcall(call,"PAD::GET_CONTROL_UNBOUND_NORMAL","i32,u32->f32",0,0xAC4BD4F1)
    return ok and type(v)=="number" and v>0.5
end
local function wheelPressed()
    local physical=pad("LB") or pad("L1") or pad("LEFT_SHOULDER")
    local native=pressed(0xAC4BD4F1)
    return physical or native, physical, native
end
local function dpadLeft()
    return pad("DPAD_LEFT") or pressed(0xAD7FCC5B) or pressed(0x1AF81D9E)
        or pressed(0xA65EBAB4)
end
local leftHeld, leftReleaseAt = false, nil
local function drop(blend)
    wheelSuspended=false
    visualSide=nil
    easeStart=nil
    if not cam then return end
    local c = cam
    cam, lastView, stale = nil, nil, 0
    if not vise.native.available() then return end
    if call("CAMERA::DOES_CAM_EXIST","i32->b",c) then
        if call("CAMERA::IS_CAM_RENDERING","i32->b",c) then
            call("CAMERA::RENDER_SCRIPT_CAMS","b,b,i32,b,b,i32->",false,(blend or 0)>0,blend or 0,true,false,0)
        end
        call("CAMERA::SET_CAM_ACTIVE","i32,b->",c,false)
        call("CAMERA::DESTROY_CAM","i32,b->",c,false)
    end
end
-- Yield rendering once, retaining the camera object for recovery.
local function suspendWheel()
    if not cam or wheelSuspended then return end
    if call("CAMERA::DOES_CAM_EXIST","i32->b",cam) then
        if call("CAMERA::IS_CAM_RENDERING","i32->b",cam) then
            call("CAMERA::RENDER_SCRIPT_CAMS","b,b,i32,b,b,i32->",false,false,0,true,false,0)
        end
        call("CAMERA::SET_CAM_ACTIVE","i32,b->",cam,false)
        wheelSuspended=true
        lastView,visualSide,easeStart=nil,nil,nil
        stale=0
    else drop() end
end
page:add_toggle("enabled","Remember shoulder","Remember the camera side without injecting shoulder-swap inputs.",enabled,function(v)
    enabled,failed = v,false
    vise.storage.set("enabled",v)
end)
page:add_toggle("walk","Keep side while walking","Experimental offset on foot. Turn off if the camera clips or sticks.",walk,function(v)
    walk=v
    vise.storage.set("walk",v)
end)
page:add_toggle("smooth","Smooth L2 transitions","Keep the walking side through focus and weapon aim. Requires walking camera.",smooth,function(v)
    smooth=v
    vise.storage.set("smooth",v)
end)
page:add_action("reset","Reset shoulder","Return to the default camera side.",function()
    swapped=false
    managed=false
    pendingAimRestore=false
    wheelSavedSide,wheelSavedManaged=false,false
end)
bridge:sync(true)
-- Only mirror the lateral offset. Keep the game's pitch, yaw, distance and FOV.
local function walking(ped,now,transition)
    if not walk or not managed or now < holdoff then drop() return end
    if call("CAMERA::IS_CINEMATIC_CAM_RENDERING","->b") or call("CAMERA::IS_GAMEPLAY_CAM_LOOKING_BEHIND","->b") then
        drop() return
    end
    if cam then
        if not call("CAMERA::DOES_CAM_EXIST","i32->b",cam) or (not wheelSuspended and not call("CAMERA::IS_CAM_RENDERING","i32->b",cam)) then
            drop() holdoff=now+700 return
        end
    elseif not call("CAMERA::IS_GAMEPLAY_CAM_RENDERING","->b") then return end
    local x,y,z=call("CAMERA::GET_GAMEPLAY_CAM_COORD","->v3")
    local a,b,yaw=call("CAMERA::GET_GAMEPLAY_CAM_ROT","i32->v3",2)
    local fov=call("CAMERA::GET_GAMEPLAY_CAM_FOV","->f32")
    local px,py,pz=call("ENTITY::GET_ENTITY_COORDS","h,b->v3",ped,false)
    local dx,dy=x-px,y-py
    local dist=dx*dx+dy*dy
    if not (dist>(transition and 0.36 or 1.44) and dist<42 and math.abs(z-pz)<4 and fov>15 and fov<120 and math.abs(yaw)<10) then
        if not wheelSuspended then drop() end
        return
    end
    local rx,ry=math.cos(yaw),math.sin(yaw)
    local side=dx*rx+dy*ry
    if math.abs(side)>1.35 then if not wheelSuspended then drop() end return end
    if lastView and lastView.x==x and lastView.y==y and lastView.yaw==yaw and
       math.abs(px-lastView.px)+math.abs(py-lastView.py)>0.01 then
        stale=stale+1
        if stale>=3 then
            drop() walk=false page:set_toggle("walk",false)
            vise.storage.set("walk",false)
            vise.log("Shoulder Memory: walking camera disabled; gameplay camera stopped following")
            return
        end
    else stale=0 end
    local dt=lastView and math.max(1,math.min(65,now-lastView.time)) or 33
    lastView={x=x,y=y,yaw=yaw,px=px,py=py,time=now}
    -- Track the native lens and distance. Do not follow its right-to-left sweep.
    if returnFromWheel then
        easeStart=wheelRecovering and nil or now
        if wheelRecovering then easeStart=nil end
        visualSide=nil
        returnFromWheel=false
        wheelRecovering=false
    end
    local target=(swapped and -1 or 1)*math.max(0.34,math.abs(side))
    if not smooth then
        visualSide=target
    elseif easeStart then
        local u=math.min(1,math.max(0,(now-easeStart)/180))
        target=side+(target-side)*u*u*(3-2*u)
        if u>=1 then easeStart=nil end
    elseif visualSide then
        target=visualSide+(target-visualSide)*(1-math.exp(-dt/60))
    end
    visualSide=target
    local offset=math.max(-1.65,math.min(1.65,target-side))
    x,y=x+rx*offset,y+ry*offset
    if not cam then
        local c=call("CAMERA::CREATE_CAMERA_WITH_PARAMS","u32,v3,v3,f32,b,i32->i32",
            vise.joaat("DEFAULT_SCRIPTED_CAMERA"),x,y,z,a,b,yaw,fov,true,2)
        if not c or c<=0 then
            if retryDelay==0 then vise.log("Shoulder Memory: waiting for gameplay camera") end
            retryDelay=math.min(5000,math.max(500,retryDelay*2))
            holdoff=now+retryDelay
            lastView,visualSide=nil,nil
            return
        end
        retryDelay=0
        cam=c
        call("CAMERA::SET_CAM_ACTIVE","i32,b->",cam,true)
        call("CAMERA::RENDER_SCRIPT_CAMS","b,b,i32,b,b,i32->",true,false,0,true,false,0)
    else
        call("CAMERA::SET_CAM_COORD","i32,v3,b->",cam,x,y,z,false)
        call("CAMERA::SET_CAM_ROT","i32,v3,i32,b->",cam,a,b,yaw,2,false)
        call("CAMERA::SET_CAM_FOV","i32,f32->",cam,fov)
        if wheelSuspended then
            call("CAMERA::SET_CAM_ACTIVE","i32,b->",cam,true)
            call("CAMERA::RENDER_SCRIPT_CAMS","b,b,i32,b,b,i32->",true,false,0,true,false,0)
            wheelSuspended=false
        end
    end
end
local function update(now)
    if not enabled or not walk then drop() wheelDown=false pendingAimRestore=false wheelSavedManaged=false return end
    local trigger=triggerPressed()
    local triggerEdge=trigger and not wheelTriggerHeld
    wheelTriggerHeld=trigger
    local backend = "none"
    if vise.input and vise.input.pad_backend then
        local ok,v=pcall(vise.input.pad_backend)
        if ok then backend=tostring(v) end
    end
    local stick=stickPressed()
    local physicalTrigger=trigger
    if backend~=lastBackend then
        lastBackend=backend
        stickArmed=false
        stickWasDown=stick
        vise.log("Shoulder Memory: controller backend="..backend)
    end
    if not stick then stickArmed=true end
    local stickEdge=stickArmed and stick and not stickWasDown and physicalTrigger
    stickWasDown=stick
    if stickEdge then
        vise.log("Shoulder Memory: L2+L3 detected via raw or sprint action; backend="..backend)
    end
    local down,physical,native=wheelPressed()
    local unbound=wheelUnbound()
    down=down or unbound
    if physical~=wheelPhysicalLast or native~=wheelNativeLast then
        wheelPhysicalLast,wheelNativeLast=physical,native
        vise.log("Shoulder Memory: L1 raw="..tostring(physical).." game="..tostring(native).." camera="..tostring(cam~=nil))
    end
    if down then
        if not wheelDown then
            wheelDown=true
            wheelRawSeen=false
            wheelUnboundSeen=false
            if not pendingAimRestore then
                wheelSavedSide,wheelSavedManaged=swapped,managed
            end
            pendingAimRestore=wheelSavedManaged
            swapped,managed=false,false
            returnFromWheel=false
            drop()
            vise.log("Shoulder Memory: wheel priority; camera reset")
        end
        wheelRawSeen=wheelRawSeen or physical
        -- Require evidence that unbound input survives native action suppression.
        wheelUnboundSeen=wheelUnboundSeen or (unbound and not native)
        wheelReleaseAt=nil
        leftHeld=dpadLeft() or pressed(0x827E9EE8)
        return
    elseif wheelDown then
        wheelReleaseAt=wheelReleaseAt or now
        -- Native release events can fire while L1 is physically held.
        -- Automatic recovery only when physical input was actually observed.
        local rawRelease=(wheelRawSeen or wheelUnboundSeen) and now-wheelReleaseAt>=180
        local explicit=(triggerEdge or stickEdge) and now-wheelReleaseAt>=350
        if not (rawRelease or explicit) then
            leftHeld=dpadLeft() or pressed(0x827E9EE8)
            return
        end
        wheelDown=false
        wheelReleaseAt=nil
        swapped,managed=false,false
        returnFromWheel=false
        wheelRecovering=false
        -- Keep native walking camera; restore remembered side only on aim.
        vise.log("Shoulder Memory: wheel closed; native camera retained")
    end
    if not enabled then drop() return end
    local ped=call("PLAYER::PLAYER_PED_ID","->h")
    if not vise.native.handle_valid(ped) then drop() leftHeld=false return end
    local left=pad("DPAD_LEFT") or dpadLeft() or pressed(0x827E9EE8)
    local edge=left and not leftHeld
    if left then
        leftHeld=true
        leftReleaseAt=nil
    elseif leftHeld then
        leftReleaseAt=leftReleaseAt or now
        if now-leftReleaseAt>=120 then leftHeld=false leftReleaseAt=nil end
    end
    if not call("PED::IS_PED_ON_FOOT","h->b",ped) or
       call("CAMERA::IS_FIRST_PERSON_AIM_CAM_ACTIVE","->b") then
        drop() return
    end
    local aiming=call("CAMERA::IS_AIM_CAM_ACTIVE","->b")
    if pendingAimRestore and (aiming or trigger) then
        swapped,managed=wheelSavedSide,wheelSavedManaged
        pendingAimRestore=false
        returnFromWheel=managed
        wheelRecovering=managed
        vise.log("Shoulder Memory: aiming shoulder restored left="..tostring(swapped))
    end
    -- Observe one combined input edge. Never synthesize a game action.
    if (stickEdge or (edge and (aiming or trigger))) and now-lastSwap>=300 then
        lastSwap=now
        swapped=not swapped
        managed=true
        if not cam then returnFromWheel=true end
        vise.log("Shoulder Memory: selected left="..tostring(swapped))
    end
    if not managed or not walk then drop() return end
    walking(ped,now,aiming or trigger)
end
vise.on_tick(function()
    local now=vise.perf.now_ms()
    if now>=pollAt then
        pollAt=now+100
        if bridge:poll() or bridge:is_dirty() then bridge:sync(true) end
    end
    if failed or not vise.native.available() then return end
    local ok,err=pcall(update,now)
    if not ok then
        failed=true
        pcall(drop)
        vise.log("Shoulder Memory paused: "..tostring(err))
    end
end)
vise.on_unload(function() pcall(drop) end)
vise.log("Shoulder Memory 0.27 ready")
