-- checks the rules in supabase/profiles.sql on an empty postgres (runs at github, linux/build.yml). psql -v ON_ERROR_STOP=1
create role anon; create role authenticated; create schema auth; create table auth.users (id uuid primary key, email text);
create function auth.uid() returns uuid language sql stable as $$ select nullif(current_setting('test.me', true), '')::uuid $$;
grant usage on schema auth, public to anon, authenticated; grant execute on function auth.uid() to anon, authenticated;
alter default privileges in schema public grant all on tables to anon, authenticated; alter default privileges in schema public grant execute on functions to anon, authenticated;
insert into auth.users values ('00000000-0000-0000-0000-00000000000b', 'anna@test'), ('00000000-0000-0000-0000-00000000000c', 'ben@test');
-- START
create or replace function public.must_fail(q text) returns void language plpgsql as $$ declare ok boolean := false; begin begin execute q; exception when others then ok := true; raise notice 'refused: % (%)', left(q, 70), sqlerrm; end; if not ok then raise exception 'WRONG, this worked: %', q; end if; end $$;
create or replace function public.must(b boolean, t text) returns void language plpgsql as $$ begin if b is not true then raise exception 'WRONG: %', t; end if; raise notice 'ok: %', t; end $$;
grant execute on function public.must_fail(text), public.must(boolean, text) to anon, authenticated;
set role anon; set test.me = '';
select must_fail($$select send_profile('anna',1,1,1,1,1,1,1,1,1,1)$$); select must_fail('select * from profiles'); select must_fail('select my_profile()'); select must_fail('select hide_profile()'); select must((select count(*) from find_profiles('')) = 0, 'nobody yet');
set role authenticated; set test.me = '00000000-0000-0000-0000-00000000000b';
select must((select count(*) from my_profile()) = 0, 'anna is not online'); select send_profile('anna_b',5,9,3600,12,2,3,1000,4,5000,6); select send_profile('anna_b',5,9,7200,13,2,3,1000,4,5000,6); select must((select name from my_profile()) = 'anna_b', 'anna is online');
select must_fail($$select send_profile('Anna',1,1,1,1,1,1,1,1,1,1)$$); select must_fail($$select send_profile('a b',1,1,1,1,1,1,1,1,1,1)$$); select must_fail($$select send_profile('anna',1,1,-1,1,1,1,1,1,1,1)$$); select must_fail($$select send_profile('anna',1,1,null,1,1,1,1,1,1,1)$$); select must_fail($$select send_profile('anna',1,1,1,999999999999999,1,1,1,1,1,1)$$);
select must_fail('select * from profiles'); select must_fail('update profiles set bosses = 99'); select must_fail('delete from profiles'); select must_fail($$insert into profiles (user_id, name) values ('00000000-0000-0000-0000-00000000000c', 'x1')$$);
set test.me = '00000000-0000-0000-0000-00000000000c';
select must_fail($$select send_profile('anna_b',1,1,1,1,1,1,1,1,1,1)$$); select send_profile('anna',1,1,1,1,1,1,1,1,1,1); select hide_profile(); select must((select count(*) from find_profiles('anna_b')) = 1, 'ben can only hide himself'); select send_profile('annaxb',1,1,1,1,1,1,1,1,1,1);
set role anon; set test.me = '';
select must((select string_agg(name || secs, ',') from find_profiles('ANNA_')) = 'anna_b7200', 'the _ is only a letter, and the newest numbers are here'); select must((select count(*) from find_profiles('%')) = 0, 'no tricks with %'); select must((select count(*) from find_profiles('')) = 2 and (select count(*) from find_profiles(null)) = 2, 'everybody');
reset role; delete from auth.users where email = 'ben@test'; select must((select count(*) from public.profiles) = 1, 'the profile goes with the account'); drop function must_fail(text), must(boolean, text); select 'ALL GOOD' as profiles;
