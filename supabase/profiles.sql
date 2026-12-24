-- pixel inferno: profiles that everybody can search in the game (name, character, bosses, monsters, play time ...).
-- how to use: supabase.com > your project > "sql editor" > paste all of this > "run". you can run it again, nothing gets lost.
-- a player is only in this table after a click on "put my profile online", and "hide my profile" takes them out again.
-- to remove a bad name yourself:  delete from public.profiles where name = 'the bad name';

create table if not exists public.profiles (
  user_id uuid primary key references auth.users (id) on delete cascade,
  name    text not null unique check (name ~ '^[a-z0-9_-]{2,16}$'),  -- two players can't have the same one
  head    integer not null, chars integer not null, secs bigint not null, mobs bigint not null, bosses bigint not null, which bigint not null,
  burned  bigint not null, chests bigint not null, flown bigint not null, planets bigint not null,
  changed timestamptz not null default now()
);
-- nobody can read or write the table. everything goes through the functions below, and they never show who the account belongs to
alter table public.profiles enable row level security;
revoke all on table public.profiles from public, anon, authenticated;

create or replace function public.send_profile(p_name text, p_head integer, p_chars integer, p_secs bigint, p_mobs bigint, p_bosses bigint, p_which bigint, p_burned bigint, p_chests bigint, p_flown bigint, p_planets bigint)
returns void language plpgsql security definer set search_path = '' as $$
declare me uuid := auth.uid(); top constant bigint := 100000000000000;
begin
  if me is null then raise exception 'sign in first'; end if;
  if p_name is null or p_name !~ '^[a-z0-9_-]{2,16}$' then raise exception 'this name does not work'; end if;
  if p_head is null or p_head not between 0 and 9999 or p_chars is null or p_chars not between 1 and 9999 then raise exception 'wrong numbers'; end if;
  if exists (select 1 from unnest(array[p_secs, p_mobs, p_bosses, p_which, p_burned, p_chests, p_flown, p_planets]) as v where v is null or v < 0 or v > top) then raise exception 'wrong numbers'; end if;
  begin
    insert into public.profiles as p values (me, p_name, p_head, p_chars, p_secs, p_mobs, p_bosses, p_which, p_burned, p_chests, p_flown, p_planets, now())
    on conflict (user_id) do update set name = excluded.name, head = excluded.head, chars = excluded.chars, secs = excluded.secs, mobs = excluded.mobs, bosses = excluded.bosses, which = excluded.which,
      burned = excluded.burned, chests = excluded.chests, flown = excluded.flown, planets = excluded.planets, changed = now();
  exception when unique_violation then raise exception 'this name is taken';
  end;
end $$;

create or replace function public.hide_profile() returns void language sql security definer set search_path = '' as $$
  delete from public.profiles where user_id = (select auth.uid());
$$;

create or replace function public.my_profile() returns table (name text) language sql stable security definer set search_path = '' as $$
  select p.name from public.profiles p where p.user_id = (select auth.uid());
$$;

-- names that start with these letters. no letters = the players who were here last
create or replace function public.find_profiles(p_name text)
returns table (name text, head integer, chars integer, secs bigint, mobs bigint, bosses bigint, which bigint, burned bigint, chests bigint, flown bigint, planets bigint)
language sql stable security definer set search_path = '' as $$
  select p.name, p.head, p.chars, p.secs, p.mobs, p.bosses, p.which, p.burned, p.chests, p.flown, p.planets from public.profiles p
  where starts_with(p.name, lower(left(coalesce(p_name, ''), 16)))
  order by (p.name = lower(p_name)) desc, p.changed desc limit 20;
$$;

revoke execute on function public.send_profile(text, integer, integer, bigint, bigint, bigint, bigint, bigint, bigint, bigint, bigint), public.hide_profile(), public.my_profile(), public.find_profiles(text) from public, anon, authenticated;
grant execute on function public.send_profile(text, integer, integer, bigint, bigint, bigint, bigint, bigint, bigint, bigint, bigint), public.hide_profile(), public.my_profile() to authenticated;
grant execute on function public.find_profiles(text) to anon, authenticated;
notify pgrst, 'reload schema';
