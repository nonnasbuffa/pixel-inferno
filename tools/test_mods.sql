-- checks the rules in supabase/mods.sql on an empty postgres (runs at github, linux/build.yml). psql -v ON_ERROR_STOP=1
-- first a very small pretend supabase, then mods.sql with the email of the boss, then this file from "-- START"
create role anon; create role authenticated; create schema auth; create table auth.users (id uuid primary key, email text);
create function auth.uid() returns uuid language sql stable as $$ select nullif(current_setting('test.me', true), '')::uuid $$;
grant usage on schema auth, public to anon, authenticated; grant execute on function auth.uid() to anon, authenticated;
alter default privileges in schema public grant all on tables to anon, authenticated; alter default privileges in schema public grant execute on functions to anon, authenticated;
insert into auth.users values ('00000000-0000-0000-0000-00000000000a', 'Boss@test'), ('00000000-0000-0000-0000-00000000000b', 'anna@test'), ('00000000-0000-0000-0000-00000000000c', 'ben@test');
-- START
create or replace function public.must_fail(q text) returns void language plpgsql as $$ declare ok boolean := false; begin begin execute q; exception when others then ok := true; raise notice 'refused: % (%)', left(q, 70), sqlerrm; end; if not ok then raise exception 'THIS SHOULD NOT WORK: %', q; end if; end $$;
create or replace function public.must(b boolean, t text) returns void language plpgsql as $$ begin if b is not true then raise exception 'WRONG: %', t; end if; raise notice 'ok: %', t; end $$;
grant execute on function public.must_fail(text), public.must(boolean, text) to anon, authenticated;
set role anon; set test.me = '';
select must_fail($$select send_mod('a mod', E'name = x\n[rules]\nspeed = 2')$$); select must_fail('select * from mod_uploads'); select must_fail('select * from mod_bosses'); select must_fail('select user_id from mods'); select must((select count(folder) from mods) = 0, 'everybody can read the list');
set role authenticated; set test.me = '00000000-0000-0000-0000-00000000000b';
select send_mod('fire cat', E'# hi\r\n Name = <b>Fire Cat</b> # x\nby = Anna\nabout = a = b\nversion = 2\n[rules]\nname = no\nspeed = 2');
select must((select name || '|' || maker || '|' || about || '|' || version || '|' || state from mod_uploads) = '<b>fire cat</b>|anna|a = b|2|waiting', 'the head is read like in the game');
select must((select count(folder) from mods) = 0, 'not online without a yes'); select must(not is_mod_boss(), 'anna is not the boss');
select must_fail($$select judge_mod('fire cat', (select rev from mod_uploads), true, '')$$); select must_fail($$update mod_uploads set state = 'yes'$$); select must_fail($$insert into mods (folder, user_id, name, maker, about, version, body) values ('x', auth.uid(), 'x', '', '', '', 'x')$$); select must_fail('delete from mods'); select must_fail($$insert into mod_bosses values (auth.uid())$$); select must_fail('select user_id from mod_uploads');
select must_fail($$select send_mod('../evil', E'name = x\n[rules]\nspeed = 2')$$); select must_fail($$select send_mod('candy world', E'name = x\n[rules]\nspeed = 2')$$); select must_fail($$select send_mod('x y', E'name = \u00e9\n[rules]\nspeed = 2')$$); select must_fail($$select send_mod('no name', E'by = x\n[rules]\nname = 2')$$); select must_fail($$select send_mod('no part', E'name = nothing here')$$); select must_fail($$select send_mod('big', 'name = x' || chr(10) || '[rules]' || repeat('a', 20000))$$); select must_fail($$select send_mod(null, null)$$);
set test.me = '00000000-0000-0000-0000-00000000000c';
select must((select count(folder) from mod_uploads) = 0, 'ben does not see the mod of anna'); select must_fail($$select send_mod('fire cat', E'name = ben\n[rules]\nspeed = 2')$$); select remove_mod('fire cat');
select send_mod('ben ' || k, E'name = ben\n[rules]\nspeed = 2') from generate_series(1, 5) k; select must_fail($$select send_mod('ben 6', E'name = ben\n[rules]\nspeed = 2')$$); select send_mod('ben 5', E'name = ben five\n[rules]\nspeed = 2');
set test.me = '00000000-0000-0000-0000-00000000000a';
select must(is_mod_boss(), 'the boss is the boss'); select must((select count(folder) from mod_uploads) = 6, 'the boss sees all'); select rev as old from mod_uploads where folder = 'fire cat' \gset
set test.me = '00000000-0000-0000-0000-00000000000b'; select send_mod('fire cat', E'name = fire cat\nby = anna\n[rules]\nspeed = 3');
set test.me = '00000000-0000-0000-0000-00000000000a'; select must_fail(format('select judge_mod(%L, %L, true, null)', 'fire cat', :'old')); select judge_mod('fire cat', rev, true, null) from mod_uploads where folder = 'fire cat'; select judge_mod('ben 1', rev, false, 'too fast') from mod_uploads where folder = 'ben 1';
set role anon; set test.me = ''; select must((select string_agg(folder || body, ',') from mods) = E'fire catname = fire cat\nby = anna\n[rules]\nspeed = 3', 'online after the yes, exactly this text');
set role authenticated; set test.me = '00000000-0000-0000-0000-00000000000b'; select send_mod('fire cat', E'name = changed\n[rules]\nspeed = 5'); select must((select name from mods) = 'fire cat', 'an update waits too, the old one stays online'); 
set test.me = '00000000-0000-0000-0000-00000000000c'; select must((select note from mod_uploads where folder = 'ben 1') = 'too fast', 'ben sees why'); select remove_mod('fire cat'); select must((select count(folder) from mods) = 1, 'ben can not delete it');
set test.me = '00000000-0000-0000-0000-00000000000b'; select remove_mod('fire cat'); select must((select count(folder) from mods) = 0, 'anna can');
reset role; delete from auth.users where email = 'ben@test'; select must((select count(*) from public.mod_uploads) = 0, 'the mods go with the account'); drop function must_fail(text), must(boolean, text); select 'ALL GOOD';
